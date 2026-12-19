#include "hyperapps/haip_message.h"

#include <assert.h>
#include <string.h>

int main(void) {
  haip_message_t message;
  haip_message_t decoded;
  char buffer[512];
  size_t written=0u;
  const char params[]="{\"limit\":10,\"filter\":[true,null]}";
  const char malformed[]="{\"v\":1,\"type\":\"request\",\"id\":1,\"id\":2}";
  const char too_deep[]="{\"v\":1,\"type\":\"request\",\"id\":1,\"service\":\"fs\",\"method\":\"list\",\"data\":[[[[[[[[[[[[[[[[[0]]]]]]]]]]]]]]]]]}";

  memset(&message,0,sizeof(message));
  message.type=HAIP_MSG_REQUEST;
  message.request_id=42u;
  message.session_id=9u;
  (void)strcpy(message.service_id,"filesystem");
  (void)strcpy(message.method,"list");
  message.data_json=params;
  message.data_json_size=sizeof(params)-1u;

  assert(haip_message_encode(&message,buffer,sizeof(buffer),&written)==HA_OK);
  assert(written>0u && written<sizeof(buffer));
  assert(haip_message_decode(buffer,written,&decoded)==HA_OK);
  assert(decoded.type==HAIP_MSG_REQUEST);
  assert(decoded.request_id==42u);
  assert(decoded.session_id==9u);
  assert(strcmp(decoded.service_id,"filesystem")==0);
  assert(strcmp(decoded.method,"list")==0);
  assert(decoded.data_json_size==sizeof(params)-1u);
  assert(memcmp(decoded.data_json,params,sizeof(params)-1u)==0);

  assert(haip_message_decode(malformed,sizeof(malformed)-1u,&decoded)==HA_ERR_INVALID_ARGUMENT);
  assert(haip_message_decode(too_deep,sizeof(too_deep)-1u,&decoded)==HA_ERR_INVALID_ARGUMENT);

  message.request_id=0u;
  assert(haip_message_encode(&message,buffer,sizeof(buffer),&written)==HA_ERR_INVALID_ARGUMENT);
  return 0;
}
