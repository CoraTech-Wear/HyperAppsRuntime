#include "hyperapps/module_envelope.h"
#include <string.h>
static void put16(uint8_t*p,uint16_t v){p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
static uint16_t get16(const uint8_t*p){return (uint16_t)(((uint16_t)p[0]<<8)|p[1]);}
static void put32(uint8_t*p,uint32_t v){p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;}
static uint32_t get32(const uint8_t*p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|(uint32_t)p[3];}
static void put64(uint8_t*p,uint64_t v){put32(p,(uint32_t)(v>>32));put32(p+4,(uint32_t)v);}
static uint64_t get64(const uint8_t*p){return ((uint64_t)get32(p)<<32)|(uint64_t)get32(p+4);}
static int valid_kind(uint8_t k){return k>=HA_MODULE_MESSAGE_CALL&&k<=HA_MODULE_MESSAGE_EVENT;}
ha_status_t ha_module_envelope_encode_v1(const ha_module_envelope_t*e,uint8_t*out,size_t cap,size_t*out_size){
 if(!e||!out||!out_size||!e->request_id||!valid_kind(e->kind)||(e->payload_size&&!e->payload))return HA_ERR_INVALID_ARGUMENT;
 if(e->payload_size>HA_MODULE_ENVELOPE_V1_MAX_PAYLOAD)return HA_ERR_LIMIT;
 if(cap<HA_MODULE_ENVELOPE_V1_HEADER_SIZE||(size_t)e->payload_size>cap-HA_MODULE_ENVELOPE_V1_HEADER_SIZE)return HA_ERR_LIMIT;
 out[0]='H';out[1]='A';out[2]='M';out[3]='1';put16(out+4,1u);out[6]=e->kind;out[7]=e->flags;
 put64(out+8,e->request_id);put32(out+16,(uint32_t)e->status);put32(out+20,e->payload_size);
 if(e->payload_size)memcpy(out+HA_MODULE_ENVELOPE_V1_HEADER_SIZE,e->payload,e->payload_size);
 *out_size=HA_MODULE_ENVELOPE_V1_HEADER_SIZE+(size_t)e->payload_size;return HA_OK;
}
ha_status_t ha_module_envelope_decode_v1(const uint8_t*in,size_t size,ha_module_envelope_t*out){
 uint32_t n;
 if(!in||!out||size<HA_MODULE_ENVELOPE_V1_HEADER_SIZE)return HA_ERR_INVALID_ARGUMENT;
 if(in[0]!='H'||in[1]!='A'||in[2]!='M'||in[3]!='1'||get16(in+4)!=1u)return HA_ERR_INVALID_ARGUMENT;
 if(!valid_kind(in[6])||!get64(in+8))return HA_ERR_INVALID_ARGUMENT;
 n=get32(in+20);if(n>HA_MODULE_ENVELOPE_V1_MAX_PAYLOAD)return HA_ERR_LIMIT;
 if((size_t)n!=size-HA_MODULE_ENVELOPE_V1_HEADER_SIZE)return HA_ERR_INVALID_ARGUMENT;
 out->kind=in[6];out->flags=in[7];out->request_id=get64(in+8);out->status=(int32_t)get32(in+16);
 out->payload_size=n;out->payload=n?in+HA_MODULE_ENVELOPE_V1_HEADER_SIZE:NULL;return HA_OK;
}