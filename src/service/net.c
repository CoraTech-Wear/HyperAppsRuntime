#define _POSIX_C_SOURCE 200809L
#include "hyperapps/runtime_net.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static ha_status_t net_wait(int fd, short events, uint32_t timeout_ms) {
  struct pollfd descriptor;
  int ready;
  descriptor.fd = fd;
  descriptor.events = events;
  descriptor.revents = 0;
  do {
    ready = poll(&descriptor, 1u, (int)timeout_ms);
  } while (ready < 0 && errno == EINTR);
  if (ready == 0) return HA_ERR_TIMEOUT;
  if (ready < 0) return HA_ERR_IO;
  if ((descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0)
    return HA_ERR_DISCONNECTED;
  return HA_OK;
}

ha_status_t ha_net_http_request(
    const char *method,
    const char *url,
    const char *request_body,
    size_t request_body_size,
    uint32_t timeout_ms,
    ha_net_response_t *response) {
  char host[256], path[1024], port[16], request[2048];
  const char *prefix = "http://";
  const char *cursor, *slash;
  size_t host_length, path_length;
  struct addrinfo hints, *addresses = NULL, *address;
  int fd = -1, connected;
  ha_status_t status = HA_ERR_IO;
  if (method == NULL || url == NULL || response == NULL ||
      timeout_ms == 0u || response->body == NULL ||
      response->body_capacity == 0u ||
      (request_body == NULL && request_body_size != 0u))
    return HA_ERR_INVALID_ARGUMENT;
  if (strncmp(url, "https://", 8u) == 0) return HA_ERR_NOT_SUPPORTED;
  if (strncmp(url, prefix, 7u) != 0) return HA_ERR_INVALID_ARGUMENT;
  cursor = url + 7u;
  slash = strchr(cursor, '/');
  host_length = slash == NULL ? strlen(cursor) : (size_t)(slash - cursor);
  if (host_length == 0u || host_length >= sizeof(host)) return HA_ERR_INVALID_ARGUMENT;
  memcpy(host, cursor, host_length);
  host[host_length] = '\0';
  path_length = slash == NULL ? 1u : strlen(slash);
  if (path_length >= sizeof(path)) return HA_ERR_LIMIT;
  if (slash == NULL) path[0] = '/', path[1] = '\0';
  else memcpy(path, slash, path_length + 1u);
  {
    char *colon = strchr(host, ':');
    if (colon != NULL) {
      if (colon == host || strlen(colon + 1u) >= sizeof(port)) return HA_ERR_INVALID_ARGUMENT;
      memcpy(port, colon + 1u, strlen(colon + 1u) + 1u);
      *colon = '\0';
    } else {
      memcpy(port, "80", 3u);
    }
  }
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host, port, &hints, &addresses) != 0) return HA_ERR_NOT_FOUND;
  for (address = addresses; address != NULL; address = address->ai_next) {
    fd = socket(address->ai_family, address->ai_socktype | SOCK_CLOEXEC,
                address->ai_protocol);
    if (fd < 0) continue;
    {
      int flags = fcntl(fd, F_GETFL, 0);
      if (flags >= 0) (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
    connected = connect(fd, address->ai_addr, address->ai_addrlen);
    if (connected == 0) break;
    if (errno == EINPROGRESS) {
      status = net_wait(fd, POLLOUT, timeout_ms);
      if (status == HA_OK) break;
    }
    (void)close(fd);
    fd = -1;
  }
  if (fd < 0) { freeaddrinfo(addresses); return status == HA_OK ? HA_ERR_IO : status; }
  freeaddrinfo(addresses);
  {
    int written = snprintf(request, sizeof(request),
                           "%s %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n"
                           "Content-Length: %zu\r\n\r\n",
                           method, path, host, request_body_size);
    if (written < 0 || (size_t)written >= sizeof(request)) {
      (void)close(fd); return HA_ERR_INVALID_ARGUMENT;
    }
    {
      size_t sent = 0u;
      size_t request_size = (size_t)written;
      while (sent < request_size) {
        ssize_t count = send(fd, request + sent, request_size - sent, MSG_NOSIGNAL);
        if (count > 0) { sent += (size_t)count; continue; }
        if (count < 0 && errno == EINTR) continue;
        if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
          status = net_wait(fd, POLLOUT, timeout_ms);
          if (status != HA_OK) { (void)close(fd); return status; }
          continue;
        }
        (void)close(fd); return HA_ERR_IO;
      }
      if (request_body_size != 0u) {
        sent = 0u;
        while (sent < request_body_size) {
          ssize_t count = send(fd, request_body + sent, request_body_size - sent, MSG_NOSIGNAL);
          if (count > 0) { sent += (size_t)count; continue; }
          if (count < 0 && errno == EINTR) continue;
          if (count < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            status = net_wait(fd, POLLOUT, timeout_ms);
            if (status != HA_OK) { (void)close(fd); return status; }
            continue;
          }
          (void)close(fd); return HA_ERR_IO;
        }
      }
    }
  }
  response->body_size = 0u;
  response->http_status = 0u;
  int header_complete = 0;
  {
    size_t used = 0u;
    unsigned char byte_buffer[4096];
    while (used < response->body_capacity) {
      status = net_wait(fd, POLLIN, timeout_ms);
      if (status != HA_OK) { (void)close(fd); return status; }
      ssize_t count = recv(fd, byte_buffer, sizeof(byte_buffer), 0);
      if (count > 0) {
        if (!header_complete) {
          char *header_end;
          char combined[4096];
          size_t copy = (size_t)count;
          if (copy > sizeof(combined) - 1u) copy = sizeof(combined) - 1u;
          memcpy(combined, byte_buffer, copy);
          combined[copy] = '\0';
          header_end = strstr(combined, "\r\n\r\n");
          if (header_end != NULL) {
            char *status_line = combined;
            char *space = strchr(status_line, ' ');
            if (space != NULL) response->http_status = (uint16_t)strtoul(space + 1u, NULL, 10);
            copy = (size_t)((header_end + 4u) - combined);
            header_complete = 1;
            if (copy < (size_t)count) {
              size_t body_count = (size_t)count - copy;
              if (body_count > response->body_capacity) body_count = response->body_capacity;
              memcpy(response->body, byte_buffer + copy, body_count);
              response->body_size = body_count;
              used = body_count;
            }
          }
        } else {
          size_t take = (size_t)count;
          if (take > response->body_capacity - used) take = response->body_capacity - used;
          memcpy(response->body + used, byte_buffer, take);
          used += take;
          response->body_size = used;
        }
        continue;
      }
      if (count == 0) break;
      if (errno == EINTR) continue;
      (void)close(fd); return HA_ERR_IO;
    }
  }
  (void)close(fd);
  if (!header_complete && response->http_status == 0u) return HA_ERR_BAD_STATE;
  return HA_OK;
}
