#include "hyperapps/module_pending.h"

#include <string.h>

static int valid_id(const char *value) {
  size_t i;
  if (value == NULL || value[0] == '\0') return 0;
  for (i = 0u; i <= HA_MODULE_PROVIDER_ID_MAX && value[i] != '\0'; ++i) {
    unsigned char ch = (unsigned char)value[i];
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch == '.'))
      return 0;
  }
  return i > 0u && i <= HA_MODULE_PROVIDER_ID_MAX;
}

static int valid_status(ha_status_t status) {
  return status == HA_OK || status == HA_ERR_INVALID_ARGUMENT ||
      status == HA_ERR_NOT_SUPPORTED || status == HA_ERR_NO_MEMORY ||
      status == HA_ERR_BUSY || status == HA_ERR_TIMEOUT ||
      status == HA_ERR_PERMISSION || status == HA_ERR_IO ||
      status == HA_ERR_INTERNAL || status == HA_ERR_BAD_STATE ||
      status == HA_ERR_ABI_MISMATCH || status == HA_ERR_LIMIT ||
      status == HA_ERR_NOT_FOUND || status == HA_ERR_CANCELLED ||
      status == HA_ERR_DISCONNECTED;
}

static ha_status_t validate_result(const ha_module_result_t *result) {
  uint32_t i;
  if (result == NULL || result->struct_size < sizeof(*result) ||
      !valid_status(result->status) ||
      result->value_count > HA_MODULE_VALUE_MAX_COUNT ||
      (result->value_count != 0u && result->values == NULL))
    return HA_ERR_INVALID_ARGUMENT;
  /* Error responses never carry result values. */
  if (result->status != HA_OK && result->value_count != 0u)
    return HA_ERR_INVALID_ARGUMENT;
  for (i = 0u; i < result->value_count; ++i) {
    ha_status_t status = ha_module_value_validate(&result->values[i]);
    if (status != HA_OK) return status;
  }
  return HA_OK;
}

/*
 * Clear the entry before invoking external callbacks. This makes cancellation
 * and completion safe against callback re-entry on the owner thread.
 */
static void finish(ha_module_pending_t *pending,
                   ha_module_pending_entry_t *entry, ha_status_t status,
                   int send_cancel, int notify_caller) {
  ha_module_result_t result;
  ha_module_completion_fn callback = entry->completion;
  void *user_data = entry->user_data;
  ha_module_request_id_t caller_request_id = entry->caller_request_id;
  ha_module_request_id_t runtime_request_id = entry->runtime_request_id;
  uint64_t provider_session_id = entry->provider_session_id;
  char provider[HA_MODULE_PROVIDER_ID_MAX + 1u];
  memcpy(provider, entry->provider_app_id, sizeof(provider));
  memset(entry, 0, sizeof(*entry));

  if (send_cancel && pending->cancel_dispatch != NULL) {
    pending->cancel_dispatch(pending->cancel_context, provider,
                             provider_session_id, runtime_request_id);
  }
  if (notify_caller && callback != NULL) {
    memset(&result, 0, sizeof(result));
    result.struct_size = (uint32_t)sizeof(result);
    result.status = status;
    callback(user_data, caller_request_id, &result);
  }
}

ha_status_t ha_module_pending_init(
    ha_module_pending_t *pending, ha_module_pending_entry_t *storage,
    size_t capacity, ha_module_cancel_dispatch_fn cancel_dispatch,
    void *cancel_context) {
  if (pending == NULL || storage == NULL || capacity == 0u ||
      capacity > HA_MODULE_PENDING_MAX) return HA_ERR_INVALID_ARGUMENT;
  memset(pending, 0, sizeof(*pending));
  memset(storage, 0, capacity * sizeof(*storage));
  pending->entries = storage;
  pending->capacity = capacity;
  pending->next_runtime_request_id = 1u;
  pending->cancel_dispatch = cancel_dispatch;
  pending->cancel_context = cancel_context;
  pending->initialized = 1u;
  return HA_OK;
}

ha_status_t ha_module_pending_allocate_id(
    ha_module_pending_t *pending, ha_module_request_id_t *out_request_id) {
  size_t attempt;
  if (pending == NULL || pending->initialized == 0u ||
      out_request_id == NULL) return HA_ERR_INVALID_ARGUMENT;

  /* At most capacity IDs can be occupied, so capacity + 1 probes suffice. */
  for (attempt = 0u; attempt <= pending->capacity; ++attempt) {
    ha_module_request_id_t candidate = pending->next_runtime_request_id;
    size_t i;
    int in_use = 0;
    if (candidate == 0u) candidate = 1u;
    pending->next_runtime_request_id =
        candidate == UINT64_MAX ? 1u : candidate + 1u;
    for (i = 0u; i < pending->capacity; ++i) {
      if (pending->entries[i].active != 0u &&
          pending->entries[i].runtime_request_id == candidate) {
        in_use = 1;
        break;
      }
    }
    if (!in_use) {
      *out_request_id = candidate;
      return HA_OK;
    }
  }
  return HA_ERR_LIMIT;
}

ha_status_t ha_module_pending_add(
    ha_module_pending_t *pending, ha_module_request_id_t runtime_request_id,
    uint64_t caller_session_id, ha_module_request_id_t caller_request_id,
    uint64_t provider_session_id, const char *caller_app_id,
    const char *provider_app_id, uint64_t deadline_monotonic_ms,
    ha_module_completion_fn completion, void *user_data) {
  size_t i, free_slot;
  if (pending == NULL || pending->initialized == 0u ||
      runtime_request_id == 0u || caller_session_id == 0u ||
      caller_request_id == 0u || provider_session_id == 0u ||
      !valid_id(caller_app_id) || !valid_id(provider_app_id) ||
      completion == NULL) return HA_ERR_INVALID_ARGUMENT;

  free_slot = pending->capacity;
  for (i = 0u; i < pending->capacity; ++i) {
    const ha_module_pending_entry_t *entry = &pending->entries[i];
    if (entry->active == 0u) {
      if (free_slot == pending->capacity) free_slot = i;
      continue;
    }
    if (entry->runtime_request_id == runtime_request_id ||
        (entry->caller_session_id == caller_session_id &&
         entry->caller_request_id == caller_request_id))
      return HA_ERR_BUSY;
  }
  if (free_slot == pending->capacity) return HA_ERR_LIMIT;

  pending->entries[free_slot].runtime_request_id = runtime_request_id;
  pending->entries[free_slot].caller_session_id = caller_session_id;
  pending->entries[free_slot].caller_request_id = caller_request_id;
  pending->entries[free_slot].provider_session_id = provider_session_id;
  pending->entries[free_slot].deadline_monotonic_ms = deadline_monotonic_ms;
  memcpy(pending->entries[free_slot].caller_app_id, caller_app_id,
         strlen(caller_app_id) + 1u);
  memcpy(pending->entries[free_slot].provider_app_id, provider_app_id,
         strlen(provider_app_id) + 1u);
  pending->entries[free_slot].completion = completion;
  pending->entries[free_slot].user_data = user_data;
  pending->entries[free_slot].active = 1u;
  return HA_OK;
}

ha_status_t ha_module_pending_complete(
    ha_module_pending_t *pending, uint64_t provider_session_id,
    ha_module_request_id_t runtime_request_id,
    const ha_module_result_t *result) {
  size_t i;
  ha_status_t status;
  if (pending == NULL || pending->initialized == 0u ||
      provider_session_id == 0u || runtime_request_id == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  status = validate_result(result);
  if (status != HA_OK) return status;

  for (i = 0u; i < pending->capacity; ++i) {
    ha_module_pending_entry_t *entry = &pending->entries[i];
    if (entry->active == 0u ||
        entry->runtime_request_id != runtime_request_id)
      continue;
    if (entry->provider_session_id != provider_session_id)
      return HA_ERR_PERMISSION;
    {
      ha_module_completion_fn callback = entry->completion;
      void *user_data = entry->user_data;
      ha_module_request_id_t caller_request_id = entry->caller_request_id;
      memset(entry, 0, sizeof(*entry));
      callback(user_data, caller_request_id, result);
    }
    return HA_OK;
  }
  return HA_ERR_NOT_FOUND;
}

ha_status_t ha_module_pending_cancel(
    ha_module_pending_t *pending, uint64_t caller_session_id,
    ha_module_request_id_t caller_request_id) {
  size_t i;
  if (pending == NULL || pending->initialized == 0u ||
      caller_session_id == 0u || caller_request_id == 0u)
    return HA_ERR_INVALID_ARGUMENT;
  for (i = 0u; i < pending->capacity; ++i) {
    ha_module_pending_entry_t *entry = &pending->entries[i];
    if (entry->active != 0u &&
        entry->caller_session_id == caller_session_id &&
        entry->caller_request_id == caller_request_id) {
      finish(pending, entry, HA_ERR_CANCELLED, 1, 1);
      return HA_OK;
    }
  }
  return HA_ERR_NOT_FOUND;
}

size_t ha_module_pending_expire(ha_module_pending_t *pending, uint64_t now_ms) {
  size_t i, count = 0u;
  if (pending == NULL || pending->initialized == 0u) return 0u;
  for (i = 0u; i < pending->capacity; ++i) {
    ha_module_pending_entry_t *entry = &pending->entries[i];
    if (entry->active != 0u && entry->deadline_monotonic_ms != 0u &&
        entry->deadline_monotonic_ms <= now_ms) {
      finish(pending, entry, HA_ERR_TIMEOUT, 1, 1);
      ++count;
    }
  }
  return count;
}

size_t ha_module_pending_caller_stopped(
    ha_module_pending_t *pending, uint64_t caller_session_id) {
  size_t i, count = 0u;
  if (pending == NULL || pending->initialized == 0u ||
      caller_session_id == 0u) return 0u;
  for (i = 0u; i < pending->capacity; ++i) {
    ha_module_pending_entry_t *entry = &pending->entries[i];
    if (entry->active != 0u &&
        entry->caller_session_id == caller_session_id) {
      /* Caller context is gone: never invoke its completion callback. */
      finish(pending, entry, HA_ERR_DISCONNECTED, 1, 0);
      ++count;
    }
  }
  return count;
}

size_t ha_module_pending_provider_stopped(
    ha_module_pending_t *pending, const char *provider_app_id,
    uint64_t provider_session_id) {
  size_t i, count = 0u;
  if (pending == NULL || pending->initialized == 0u ||
      !valid_id(provider_app_id) || provider_session_id == 0u) return 0u;
  for (i = 0u; i < pending->capacity; ++i) {
    ha_module_pending_entry_t *entry = &pending->entries[i];
    if (entry->active != 0u &&
        entry->provider_session_id == provider_session_id &&
        strcmp(entry->provider_app_id, provider_app_id) == 0) {
      finish(pending, entry, HA_ERR_DISCONNECTED, 0, 1);
      ++count;
    }
  }
  return count;
}
