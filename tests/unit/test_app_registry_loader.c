#define _POSIX_C_SOURCE 200809L
#include "hyperapps/app_registry_loader.h"

#include <assert.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define PKG_A "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
#define MAN_A "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789"
#define PKG_B "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210"
#define MAN_B "0011223344556677001122334455667700112233445566770011223344556677"
#define HEX63 "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcde"
#define HEXBAD "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdeg"

static ha_app_record_t g_records[HA_APP_REGISTRY_MAX_RECORDS];
static ha_app_component_t g_components[HA_APP_REGISTRY_MAX_COMPONENTS];
static uint8_t g_scratch[HA_APP_REGISTRY_MAX_FILE_SIZE];

static const char *const k_valid =
    "HAREG 1\n"
    "APP org.example.reader 1001 1001 1 " PKG_A " " MAN_A "\n"
    "COMPONENT org.example.reader app\n"
    "COMPONENT org.example.reader decoder\n"
    "APP org.example.player 1002 1003 0 " PKG_B " " MAN_B "\n"
    "COMPONENT org.example.player main\n"
    "END 2 3\n";

static void write_text(const char *path, const char *text) {
  int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  size_t length = strlen(text), offset = 0u;
  assert(fd >= 0);
  while (offset < length) {
    ssize_t count = write(fd, text + offset, length - offset);
    assert(count > 0);
    offset += (size_t)count;
  }
  assert(close(fd) == 0);
  assert(chmod(path, 0600) == 0);
}

static ha_status_t load_file(const char *root, const char *name, uint32_t uid,
                             ha_app_registry_t *registry, size_t *out_apps,
                             size_t *out_components) {
  return ha_app_registry_load_file(root, name, uid, registry, g_records,
      HA_APP_REGISTRY_MAX_RECORDS, g_components,
      HA_APP_REGISTRY_MAX_COMPONENTS, out_apps, out_components,
      g_scratch, sizeof(g_scratch));
}

static void expect_reject(const char *root, const char *path, uint32_t uid,
                          const char *text, ha_status_t expected) {
  ha_app_registry_t registry;
  size_t apps = 123u, components = 456u;
  write_text(path, text);
  memset(&registry, 0xA5, sizeof(registry));
  assert(load_file(root, "apps.registry", uid, &registry, &apps, &components) == expected);
  assert(registry.initialized == 0u);
  assert(apps == 0u && components == 0u);
}

int main(void) {
  char root[] = "/tmp/ha-registry-test-XXXXXX";
  char path[512], link_path[512], dir_path[512];
  ha_app_registry_t registry;
  size_t apps = 0u, components = 0u;
  ha_app_record_t found;
  char app_id[HA_APP_REGISTRY_ID_MAX + 1u];
  uint32_t uid = (uint32_t)geteuid();
  int written;

  assert(strlen(PKG_A) == HA_APP_REGISTRY_DIGEST_HEX_SIZE);
  assert(strlen(MAN_A) == HA_APP_REGISTRY_DIGEST_HEX_SIZE);
  assert(strlen(HEX63) == HA_APP_REGISTRY_DIGEST_HEX_SIZE - 1u);
  assert(strlen(HEXBAD) == HA_APP_REGISTRY_DIGEST_HEX_SIZE);

  assert(mkdtemp(root) != NULL);
  assert(chmod(root, 0700) == 0);
  written = snprintf(path, sizeof(path), "%s/apps.registry", root);
  assert(written > 0 && (size_t)written < sizeof(path));
  write_text(path, k_valid);

  assert(load_file(root, "apps.registry", uid, &registry, &apps,
                   &components) == HA_OK);
  assert(apps == 2u && components == 3u);
  assert(registry.initialized == 1u);
  assert(registry.capacity == HA_APP_REGISTRY_MAX_RECORDS);
  assert(ha_app_registry_find(&registry, "org.example.reader", &found) == HA_OK);
  assert(found.uid == 1001u && found.gid == 1001u && found.enabled == 1u);
  assert(strcmp(found.package_digest, PKG_A) == 0);
  assert(strcmp(found.manifest_digest, MAN_A) == 0);
  assert(ha_app_registry_find(&registry, "org.example.player", &found) == HA_OK);
  assert(found.uid == 1002u && found.gid == 1003u && found.enabled == 0u);
  assert(strcmp(g_components[0].app_id, "org.example.reader") == 0);
  assert(strcmp(g_components[0].component_id, "app") == 0);
  assert(strcmp(g_components[1].app_id, "org.example.reader") == 0);
  assert(strcmp(g_components[1].component_id, "decoder") == 0);
  assert(strcmp(g_components[2].app_id, "org.example.player") == 0);
  assert(strcmp(g_components[2].component_id, "main") == 0);
  assert(ha_app_registry_resolve_peer(&registry, 1001u, 1001u, app_id) == HA_OK);
  assert(strcmp(app_id, "org.example.reader") == 0);
  assert(ha_app_registry_resolve_peer(&registry, 1002u, 1003u, app_id) ==
         HA_ERR_NOT_FOUND);

  /* Empty registry is a valid, explicit deny-all file. */
  write_text(path, "HAREG 1\nEND 0 0\n");
  assert(load_file(root, "apps.registry", uid, &registry, &apps,
                   &components) == HA_OK);
  assert(apps == 0u && components == 0u && registry.initialized == 1u);

  /* Framing, header and version errors. */
  expect_reject(root, path, uid, "HAREGX 1\nEND 0 0\n", HA_ERR_INVALID_ARGUMENT);
  expect_reject(root, path, uid, "HAREG 2\nEND 0 0\n", HA_ERR_NOT_SUPPORTED);
  expect_reject(root, path, uid, "", HA_ERR_INVALID_ARGUMENT);
  expect_reject(root, path, uid, "HAREG 1\nEND 0 0", HA_ERR_INVALID_ARGUMENT);
  expect_reject(root, path, uid, "HAREG 1\r\nEND 0 0\r\n",
                HA_ERR_INVALID_ARGUMENT);
  expect_reject(root, path, uid, "HAREG 1\n\nEND 0 0\n",
                HA_ERR_INVALID_ARGUMENT);
  expect_reject(root, path, uid, "HAREG 1 \nEND 0 0\n",
                HA_ERR_INVALID_ARGUMENT);
  expect_reject(root, path, uid,
                "HAREG 1\nEND 0 0\nAPP org.example.reader 1 1 1 " PKG_A " " MAN_A "\n",
                HA_ERR_INVALID_ARGUMENT);
  expect_reject(root, path, uid,
                "HAREG 1\nAPP org.example.reader 1 1 1 " PKG_A " " MAN_A "\n",
                HA_ERR_INVALID_ARGUMENT);

  /* Duplicate/conflicting declarations. */
  expect_reject(root, path, uid,
                "HAREG 1\n"
                "APP org.example.reader 1 1 1 " PKG_A " " MAN_A "\n"
                "APP org.example.reader 2 2 1 " PKG_A " " MAN_A "\n"
                "END 2 0\n", HA_ERR_BUSY);
  expect_reject(root, path, uid,
                "HAREG 1\n"
                "APP org.example.reader 1 1 1 " PKG_A " " MAN_A "\n"
                "COMPONENT org.example.reader app\n"
                "COMPONENT org.example.reader app\n"
                "END 1 2\n", HA_ERR_BUSY);
  expect_reject(root, path, uid,
                "HAREG 1\nCOMPONENT org.example.reader app\nEND 0 1\n",
                HA_ERR_INVALID_ARGUMENT);
  expect_reject(root, path, uid,
                "HAREG 1\n"
                "APP org.example.reader 1 1 1 " PKG_A " " MAN_A "\n"
                "END 2 0\n", HA_ERR_INVALID_ARGUMENT);

  /* Field range/termination errors. */
  expect_reject(root, path, uid,
                "HAREG 1\nAPP org.example.reader 4294967296 1 1 " PKG_A " " MAN_A "\nEND 1 0\n",
                HA_ERR_INVALID_ARGUMENT);
  expect_reject(root, path, uid,
                "HAREG 1\nAPP org.example.reader 01001 1 1 " PKG_A " " MAN_A "\nEND 1 0\n",
                HA_ERR_INVALID_ARGUMENT);
  expect_reject(root, path, uid,
                "HAREG 1\nAPP org.example.reader 1 1 2 " PKG_A " " MAN_A "\nEND 1 0\n",
                HA_ERR_INVALID_ARGUMENT);
  expect_reject(root, path, uid,
                "HAREG 1\nAPP org.example.reader 1 1 1 " HEX63 " " MAN_A "\nEND 1 0\n",
                HA_ERR_INVALID_ARGUMENT);
  expect_reject(root, path, uid,
                "HAREG 1\nAPP org.example.reader 1 1 1 " HEXBAD " " MAN_A "\nEND 1 0\n",
                HA_ERR_INVALID_ARGUMENT);
  /* A short final digest must be rejected without reading beyond an
   * exactly-sized caller scratch buffer. */
  {
    const char malformed[] =
        "HAREG 1\nAPP org.example.reader 1 1 1 " PKG_A " a\nEND 1 0\n";
    uint8_t exact_scratch[sizeof(malformed) - 1u];
    ha_app_record_t exact_records[1];
    ha_app_component_t exact_components[1];
    ha_app_registry_t exact_registry;
    size_t exact_apps = 99u, exact_component_count = 99u;
    write_text(path, malformed);
    assert(ha_app_registry_load_file(root, "apps.registry", uid,
        &exact_registry, exact_records, 1u, exact_components, 1u,
        &exact_apps, &exact_component_count, exact_scratch,
        sizeof(exact_scratch)) == HA_ERR_INVALID_ARGUMENT);
    assert(exact_registry.initialized == 0u);
    assert(exact_apps == 0u && exact_component_count == 0u);
  }
  {
    char too_long_id[65];
    char line[512];
    memset(too_long_id, 'a', 64u);
    too_long_id[64] = '\0';
    written = snprintf(line, sizeof(line),
        "HAREG 1\nAPP %s 1 1 1 %s %s\nEND 1 0\n", too_long_id, PKG_A, MAN_A);
    assert(written > 0 && (size_t)written < sizeof(line));
    expect_reject(root, path, uid, line, HA_ERR_INVALID_ARGUMENT);
  }
  {
    char big[512];
    char too_long_line[301];
    memset(too_long_line, 'a', 300u);
    too_long_line[300] = '\0';
    written = snprintf(big, sizeof(big), "HAREG 1\n%s\nEND 0 0\n",
                       too_long_line);
    assert(written > 0 && (size_t)written < sizeof(big));
    expect_reject(root, path, uid, big, HA_ERR_INVALID_ARGUMENT);
  }

  /* Storage and scratch capacity limits. */
  write_text(path, k_valid);
  {
    ha_app_registry_t small_registry;
    ha_app_record_t one[1];
    size_t a = 9u, c = 9u;
    assert(ha_app_registry_load_file(root, "apps.registry", uid,
        &small_registry, one, 1u, g_components, HA_APP_REGISTRY_MAX_COMPONENTS,
        &a, &c, g_scratch, sizeof(g_scratch)) == HA_ERR_LIMIT);
    assert(small_registry.initialized == 0u && a == 0u && c == 0u);
  }
  {
    ha_app_registry_t small_registry;
    ha_app_component_t two[2];
    size_t a = 9u, c = 9u;
    assert(ha_app_registry_load_file(root, "apps.registry", uid,
        &small_registry, g_records, HA_APP_REGISTRY_MAX_RECORDS, two, 2u,
        &a, &c, g_scratch, sizeof(g_scratch)) == HA_ERR_LIMIT);
    assert(small_registry.initialized == 0u && a == 0u && c == 0u);
  }
  {
    ha_app_registry_t small_registry;
    size_t a = 9u, c = 9u;
    assert(ha_app_registry_load_file(root, "apps.registry", uid,
        &small_registry, g_records, HA_APP_REGISTRY_MAX_RECORDS, g_components,
        HA_APP_REGISTRY_MAX_COMPONENTS, &a, &c, g_scratch, 8u) == HA_ERR_LIMIT);
    assert(small_registry.initialized == 0u);
  }

  /* Ownership / permissions / symlink / path rules. */
  assert(load_file(root, "apps.registry", uid + 1u, &registry, &apps,
                   &components) == HA_ERR_PERMISSION);
  assert(registry.initialized == 0u);
  assert(chmod(path, 0660) == 0);
  assert(load_file(root, "apps.registry", uid, &registry, &apps,
                   &components) == HA_ERR_PERMISSION);
  assert(chmod(path, 0600) == 0);
  assert(chmod(root, 0770) == 0);
  assert(load_file(root, "apps.registry", uid, &registry, &apps,
                   &components) == HA_ERR_PERMISSION);
  assert(chmod(root, 0700) == 0);
  written = snprintf(link_path, sizeof(link_path), "%s/apps.link", root);
  assert(written > 0 && (size_t)written < sizeof(link_path));
  assert(symlink("apps.registry", link_path) == 0);
  assert(load_file(root, "apps.link", uid, &registry, &apps,
                   &components) == HA_ERR_PERMISSION);
  assert(registry.initialized == 0u);
  assert(load_file(root, "../apps.registry", uid, &registry, &apps,
                   &components) == HA_ERR_INVALID_ARGUMENT);
  assert(load_file(root, "sub/apps.registry", uid, &registry, &apps,
                   &components) == HA_ERR_INVALID_ARGUMENT);
  assert(load_file(root, "..", uid, &registry, &apps, &components) ==
         HA_ERR_INVALID_ARGUMENT);
  assert(load_file(root, ".", uid, &registry, &apps, &components) ==
         HA_ERR_INVALID_ARGUMENT);
  assert(load_file(root, "", uid, &registry, &apps, &components) ==
         HA_ERR_INVALID_ARGUMENT);
  written = snprintf(dir_path, sizeof(dir_path), "%s/adir", root);
  assert(written > 0 && (size_t)written < sizeof(dir_path));
  assert(mkdir(dir_path, 0700) == 0);
  assert(load_file(root, "adir", uid, &registry, &apps, &components) ==
         HA_ERR_INVALID_ARGUMENT);

  /* Oversized file fails before parsing. */
  {
    int fd = open(path, O_WRONLY | O_TRUNC);
    assert(fd >= 0);
    assert(ftruncate(fd, (off_t)HA_APP_REGISTRY_MAX_FILE_SIZE + 1) == 0);
    assert(close(fd) == 0);
    assert(load_file(root, "apps.registry", uid, &registry, &apps,
                     &components) == HA_ERR_LIMIT);
    assert(registry.initialized == 0u && apps == 0u && components == 0u);
  }

  assert(unlink(path) == 0);
  assert(unlink(link_path) == 0);
  assert(rmdir(dir_path) == 0);
  assert(rmdir(root) == 0);
  puts("App registry loader tests passed");
  return 0;
}
