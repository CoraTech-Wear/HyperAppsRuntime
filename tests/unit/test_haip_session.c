#include "hyperapps/haip_session.h"

#include <assert.h>
#include <string.h>

int main(void) {
  haip_session_t session;
  haip_message_t hello;
  haip_message_t welcome;
  haip_message_t request;
  memset(&hello,0,sizeof(hello));
  memset(&request,0,sizeof(request));
  haip_session_init(&session);
  hello.type=HAIP_MSG_HELLO;
  (void)strcpy(hello.app_id,"reader.app");
  assert(haip_session_accept_hello(&session,&hello,"other.app",17u,&welcome)==HA_ERR_PERMISSION);
  assert(session.state==HAIP_SESSION_WAIT_HELLO);
  assert(haip_session_accept_hello(&session,&hello,"reader.app",17u,&welcome)==HA_OK);
  assert(session.state==HAIP_SESSION_AUTHENTICATED);
  assert(welcome.type==HAIP_MSG_WELCOME && welcome.session_id==17u);
  request.type=HAIP_MSG_REQUEST;
  request.session_id=16u;
  assert(haip_session_validate_message(&session,&request)==HA_ERR_PERMISSION);
  request.session_id=17u;
  assert(haip_session_validate_message(&session,&request)==HA_OK);
  haip_session_close(&session);
  assert(haip_session_validate_message(&session,&request)==HA_ERR_DISCONNECTED);
  return 0;
}
