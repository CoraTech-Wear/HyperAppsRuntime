#include "hyperapps/runtime_crypto.h"

#include <string.h>

typedef struct sha256_context {
  uint32_t state[8];
  uint64_t bit_count;
  uint8_t block[64];
  size_t block_used;
} sha256_context_t;

static uint32_t rotate_right(uint32_t value, uint32_t count) {
  return (value >> count) | (value << (32u - count));
}

static uint32_t read_be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
         ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void write_be32(uint8_t *p, uint32_t value) {
  p[0] = (uint8_t)(value >> 24);
  p[1] = (uint8_t)(value >> 16);
  p[2] = (uint8_t)(value >> 8);
  p[3] = (uint8_t)value;
}

static void sha256_transform(sha256_context_t *context, const uint8_t block[64]) {
  static const uint32_t constants[64] = {
    0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
    0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
    0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
    0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
    0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
    0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
    0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
    0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
  };
  uint32_t words[64];
  uint32_t a,b,c,d,e,f,g,h;
  size_t i;
  for (i=0u;i<16u;++i) words[i]=read_be32(block+i*4u);
  for (;i<64u;++i) {
    uint32_t s0=rotate_right(words[i-15u],7u)^rotate_right(words[i-15u],18u)^ (words[i-15u]>>3);
    uint32_t s1=rotate_right(words[i-2u],17u)^rotate_right(words[i-2u],19u)^ (words[i-2u]>>10);
    words[i]=words[i-16u]+s0+words[i-7u]+s1;
  }
  a=context->state[0]; b=context->state[1]; c=context->state[2]; d=context->state[3];
  e=context->state[4]; f=context->state[5]; g=context->state[6]; h=context->state[7];
  for(i=0u;i<64u;++i){
    uint32_t S1=rotate_right(e,6u)^rotate_right(e,11u)^rotate_right(e,25u);
    uint32_t ch=(e&f)^((~e)&g);
    uint32_t temp1=h+S1+ch+constants[i]+words[i];
    uint32_t S0=rotate_right(a,2u)^rotate_right(a,13u)^rotate_right(a,22u);
    uint32_t maj=(a&b)^(a&c)^(b&c);
    uint32_t temp2=S0+maj;
    h=g;g=f;f=e;e=d+temp1;d=c;c=b;b=a;a=temp1+temp2;
  }
  context->state[0]+=a;context->state[1]+=b;context->state[2]+=c;context->state[3]+=d;
  context->state[4]+=e;context->state[5]+=f;context->state[6]+=g;context->state[7]+=h;
}

static void sha256_init(sha256_context_t *context) {
  static const uint32_t initial[8]={0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,
                                   0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u};
  memcpy(context->state, initial, sizeof(initial));
  context->bit_count=0u;context->block_used=0u;
}

static void sha256_update(sha256_context_t *context,const void *data,size_t size) {
  const uint8_t *bytes=(const uint8_t *)data;
  context->bit_count += (uint64_t)size*8u;
  while(size>0u){
    size_t take=64u-context->block_used;
    if(take>size) take=size;
    memcpy(context->block+context->block_used,bytes,take);
    context->block_used+=take;bytes+=take;size-=take;
    if(context->block_used==64u){sha256_transform(context,context->block);context->block_used=0u;}
  }
}

static void sha256_final(sha256_context_t *context,uint8_t digest[32]) {
  uint64_t bits=context->bit_count;
  size_t i=context->block_used;
  context->block[i++]=0x80u;
  if(i>56u){while(i<64u)context->block[i++]=0u;sha256_transform(context,context->block);i=0u;}
  while(i<56u)context->block[i++]=0u;
  for(i=0u;i<8u;++i)context->block[63u-i]=(uint8_t)(bits>>(i*8u));
  sha256_transform(context,context->block);
  for(i=0u;i<8u;++i)write_be32(digest+i*4u,context->state[i]);
}

ha_status_t ha_crypto_sha256(const void *data,size_t size,uint8_t out_digest[32]) {
  sha256_context_t context;
  if((data==NULL && size!=0u)||out_digest==NULL)return HA_ERR_INVALID_ARGUMENT;
  sha256_init(&context);sha256_update(&context,data,size);sha256_final(&context,out_digest);
  return HA_OK;
}

ha_status_t ha_crypto_hmac_sha256(const void *key,size_t key_size,const void *data,size_t data_size,
                                  uint8_t out_digest[32]) {
  uint8_t normalized[64],inner[64],digest[32];
  sha256_context_t context;
  size_t i;
  if(key==NULL||key_size==0u||out_digest==NULL||(data==NULL&&data_size!=0u))return HA_ERR_INVALID_ARGUMENT;
  memset(normalized,0,sizeof(normalized));
  if(key_size>64u){
    if(ha_crypto_sha256(key,key_size,normalized)!=HA_OK)return HA_ERR_INTERNAL;
  }else memcpy(normalized,key,key_size);
  for(i=0u;i<64u;++i)inner[i]=(uint8_t)(normalized[i]^0x36u);
  sha256_init(&context);sha256_update(&context,inner,sizeof(inner));sha256_update(&context,data,data_size);
  sha256_final(&context,digest);
  for(i=0u;i<64u;++i)inner[i]=(uint8_t)(normalized[i]^0x5cu);
  sha256_init(&context);sha256_update(&context,inner,sizeof(inner));sha256_update(&context,digest,sizeof(digest));
  sha256_final(&context,out_digest);
  memset(normalized,0,sizeof(normalized));memset(inner,0,sizeof(inner));memset(digest,0,sizeof(digest));
  return HA_OK;
}
