#include "hyperapps/module_envelope.h"
#include <assert.h>
#include <string.h>
int main(void){
 uint8_t wire[64];size_t used=0u;ha_module_envelope_t a,b;static const uint8_t p[]={0x10u,0x20u,0x30u};
 memset(&a,0,sizeof(a));a.kind=HA_MODULE_MESSAGE_CALL;a.request_id=42u;a.payload=p;a.payload_size=sizeof(p);
 assert(ha_module_envelope_encode_v1(&a,wire,sizeof(wire),&used)==HA_OK);
 assert(used==HA_MODULE_ENVELOPE_V1_HEADER_SIZE+sizeof(p));
 assert(ha_module_envelope_decode_v1(wire,used,&b)==HA_OK);
 assert(b.kind==HA_MODULE_MESSAGE_CALL&&b.request_id==42u&&b.payload_size==sizeof(p));
 assert(memcmp(b.payload,p,sizeof(p))==0);
 assert(ha_module_envelope_decode_v1(wire,used-1u,&b)==HA_ERR_INVALID_ARGUMENT);
 wire[6]=99u;assert(ha_module_envelope_decode_v1(wire,used,&b)==HA_ERR_INVALID_ARGUMENT);
 return 0;
}