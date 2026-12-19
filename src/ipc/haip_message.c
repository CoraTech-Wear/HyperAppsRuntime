#include "hyperapps/haip_message.h"

#include <string.h>

typedef struct json_cursor {
  const char *s;
  size_t n;
  size_t p;
  unsigned depth;
} json_cursor_t;

static void skip_ws(json_cursor_t *c) {
  while (c->p < c->n && (c->s[c->p] == ' ' || c->s[c->p] == '\n' ||
         c->s[c->p] == '\r' || c->s[c->p] == '\t')) c->p++;
}

static int valid_utf8(const unsigned char *s, size_t n) {
  size_t i=0u;
  while(i<n) {
    unsigned char a=s[i++];
    if(a<0x80u) continue;
    if(a>=0xc2u && a<=0xdfu) {
      if(i>=n || (s[i]&0xc0u)!=0x80u) return 0;
      i++;
    } else if(a>=0xe0u && a<=0xefu) {
      unsigned char b,d;
      if(n-i<2u) return 0;
      b=s[i++]; d=s[i++];
      if((b&0xc0u)!=0x80u || (d&0xc0u)!=0x80u) return 0;
      if((a==0xe0u && b<0xa0u) || (a==0xedu && b>=0xa0u)) return 0;
    } else if(a>=0xf0u && a<=0xf4u) {
      unsigned char b,d,e;
      if(n-i<3u) return 0;
      b=s[i++]; d=s[i++]; e=s[i++];
      if((b&0xc0u)!=0x80u || (d&0xc0u)!=0x80u || (e&0xc0u)!=0x80u) return 0;
      if((a==0xf0u && b<0x90u) || (a==0xf4u && b>=0x90u)) return 0;
    } else return 0;
  }
  return 1;
}

static int hex_digit(char ch) {
  if (ch >= '0' && ch <= '9') return ch - '0';
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
  return -1;
}

static int parse_string(json_cursor_t *c, const char **start, size_t *length,
                        char *decoded, size_t decoded_capacity) {
  size_t used = 0u;
  if (c->p >= c->n || c->s[c->p] != '"') return 0;
  c->p++;
  if (start != NULL) *start = c->s + c->p;
  while (c->p < c->n) {
    unsigned char ch = (unsigned char)c->s[c->p++];
    if (ch == '"') {
      if (length != NULL) *length = (size_t)((c->s + c->p - 1u) - *start);
      if (decoded != NULL) {
        if (used >= decoded_capacity) return 0;
        decoded[used] = '\0';
      }
      return 1;
    }
    if (ch < 0x20u) return 0;
    if (ch == '\\') {
      unsigned value;
      char escaped;
      if (c->p >= c->n) return 0;
      escaped = c->s[c->p++];
      if (escaped == '"' || escaped == '\\' || escaped == '/') value = (unsigned char)escaped;
      else if (escaped == 'b') value = 8u;
      else if (escaped == 'f') value = 12u;
      else if (escaped == 'n') value = 10u;
      else if (escaped == 'r') value = 13u;
      else if (escaped == 't') value = 9u;
      else if (escaped == 'u') {
        int h0, h1, h2, h3;
        if (c->n - c->p < 4u) return 0;
        h0=hex_digit(c->s[c->p]); h1=hex_digit(c->s[c->p+1u]);
        h2=hex_digit(c->s[c->p+2u]); h3=hex_digit(c->s[c->p+3u]);
        if (h0<0 || h1<0 || h2<0 || h3<0) return 0;
        value=(unsigned)((h0<<12)|(h1<<8)|(h2<<4)|h3);
        c->p += 4u;
        /* Envelope identifiers are deliberately ASCII-only. */
        if (value > 0x7fu) return 0;
      } else return 0;
      ch = (unsigned char)value;
    }
    if (decoded != NULL) {
      if (used + 1u >= decoded_capacity || ch == 0u) return 0;
      decoded[used++] = (char)ch;
    }
  }
  return 0;
}

static int parse_number(json_cursor_t *c, uint64_t *out) {
  uint64_t value = 0u;
  size_t start = c->p;
  if (c->p >= c->n || c->s[c->p] < '0' || c->s[c->p] > '9') return 0;
  if (c->s[c->p] == '0' && c->p + 1u < c->n &&
      c->s[c->p+1u] >= '0' && c->s[c->p+1u] <= '9') return 0;
  while (c->p < c->n && c->s[c->p] >= '0' && c->s[c->p] <= '9') {
    unsigned digit = (unsigned)(c->s[c->p++] - '0');
    if (value > (UINT64_MAX - digit) / 10u) return 0;
    value = value * 10u + digit;
  }
  if (c->p == start) return 0;
  *out = value;
  return 1;
}

static int parse_value(json_cursor_t *c);

static int parse_array(json_cursor_t *c) {
  c->p++;
  skip_ws(c);
  if (c->p < c->n && c->s[c->p] == ']') { c->p++; return 1; }
  for (;;) {
    if (!parse_value(c)) return 0;
    skip_ws(c);
    if (c->p >= c->n) return 0;
    if (c->s[c->p] == ']') { c->p++; return 1; }
    if (c->s[c->p++] != ',') return 0;
    skip_ws(c);
  }
}

static int parse_object(json_cursor_t *c) {
  c->p++;
  skip_ws(c);
  if (c->p < c->n && c->s[c->p] == '}') { c->p++; return 1; }
  for (;;) {
    if (!parse_string(c, NULL, NULL, NULL, 0u)) return 0;
    skip_ws(c);
    if (c->p >= c->n || c->s[c->p++] != ':') return 0;
    skip_ws(c);
    if (!parse_value(c)) return 0;
    skip_ws(c);
    if (c->p >= c->n) return 0;
    if (c->s[c->p] == '}') { c->p++; return 1; }
    if (c->s[c->p++] != ',') return 0;
    skip_ws(c);
  }
}

static int parse_value(json_cursor_t *c) {
  if (c->depth >= HAIP_JSON_MAX_DEPTH || c->p >= c->n) return 0;
  if (c->s[c->p] == '{' || c->s[c->p] == '[') {
    char opener = c->s[c->p];
    c->depth++;
    if (opener == '{' ? !parse_object(c) : !parse_array(c)) return 0;
    c->depth--;
    return 1;
  }
  if (c->s[c->p] == '"') return parse_string(c, NULL, NULL, NULL, 0u);
  if (c->s[c->p] == 't' && c->n-c->p >= 4u && memcmp(c->s+c->p,"true",4u)==0) { c->p+=4u; return 1; }
  if (c->s[c->p] == 'f' && c->n-c->p >= 5u && memcmp(c->s+c->p,"false",5u)==0) { c->p+=5u; return 1; }
  if (c->s[c->p] == 'n' && c->n-c->p >= 4u && memcmp(c->s+c->p,"null",4u)==0) { c->p+=4u; return 1; }
  if (c->s[c->p] == '-' || (c->s[c->p] >= '0' && c->s[c->p] <= '9')) {
    if (c->s[c->p] == '-') c->p++;
    if (c->p >= c->n || c->s[c->p] < '0' || c->s[c->p] > '9') return 0;
    if (c->s[c->p] == '0') c->p++;
    else while (c->p < c->n && c->s[c->p] >= '0' && c->s[c->p] <= '9') c->p++;
    if (c->p < c->n && c->s[c->p] == '.') {
      c->p++;
      if (c->p >= c->n || c->s[c->p] < '0' || c->s[c->p] > '9') return 0;
      while (c->p < c->n && c->s[c->p] >= '0' && c->s[c->p] <= '9') c->p++;
    }
    if (c->p < c->n && (c->s[c->p] == 'e' || c->s[c->p] == 'E')) {
      c->p++;
      if (c->p < c->n && (c->s[c->p] == '+' || c->s[c->p] == '-')) c->p++;
      if (c->p >= c->n || c->s[c->p] < '0' || c->s[c->p] > '9') return 0;
      while (c->p < c->n && c->s[c->p] >= '0' && c->s[c->p] <= '9') c->p++;
    }
    return 1;
  }
  return 0;
}

static int copy_string(json_cursor_t *c, char *out, size_t capacity) {
  return parse_string(c, NULL, NULL, out, capacity);
}

static int append_char(char *out, size_t cap, size_t *used, char ch) {
  if (*used >= cap) return 0;
  out[(*used)++] = ch;
  return 1;
}

static int append_text(char *out, size_t cap, size_t *used, const char *s) {
  while (*s != '\0') if (!append_char(out, cap, used, *s++)) return 0;
  return 1;
}

static int append_u64(char *out, size_t cap, size_t *used, uint64_t value) {
  char digits[20];
  size_t count=0u;
  do { digits[count++]=(char)('0'+(value%10u)); value/=10u; } while(value!=0u);
  while(count>0u) if(!append_char(out,cap,used,digits[--count])) return 0;
  return 1;
}

static int safe_identifier(const char *s, size_t max) {
  size_t i=0u;
  if (s[0]=='\0') return 0;
  while(s[i]!='\0') {
    unsigned char ch=(unsigned char)s[i];
    if(i>=max || !((ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||
       (ch>='0'&&ch<='9')||ch=='_'||ch=='-'||ch=='.')) return 0;
    i++;
  }
  return 1;
}

static const char *type_name(haip_message_type_t type) {
  switch(type) {
    case HAIP_MSG_HELLO:return "hello"; case HAIP_MSG_WELCOME:return "welcome";
    case HAIP_MSG_REQUEST:return "request"; case HAIP_MSG_RESPONSE:return "response";
    case HAIP_MSG_CANCEL:return "cancel"; case HAIP_MSG_EVENT:return "event";
    case HAIP_MSG_ERROR:return "error"; case HAIP_MSG_PING:return "ping";
    case HAIP_MSG_PONG:return "pong"; default:return NULL;
  }
}

static haip_message_type_t parse_type(const char *s) {
  if(strcmp(s,"hello")==0)return HAIP_MSG_HELLO;
  if(strcmp(s,"welcome")==0)return HAIP_MSG_WELCOME;
  if(strcmp(s,"request")==0)return HAIP_MSG_REQUEST;
  if(strcmp(s,"response")==0)return HAIP_MSG_RESPONSE;
  if(strcmp(s,"cancel")==0)return HAIP_MSG_CANCEL;
  if(strcmp(s,"event")==0)return HAIP_MSG_EVENT;
  if(strcmp(s,"error")==0)return HAIP_MSG_ERROR;
  if(strcmp(s,"ping")==0)return HAIP_MSG_PING;
  if(strcmp(s,"pong")==0)return HAIP_MSG_PONG;
  return 0;
}

static ha_status_t validate_message(const haip_message_t *m) {
  if(type_name(m->type)==NULL)return HA_ERR_INVALID_ARGUMENT;
  if(m->type==HAIP_MSG_HELLO && !safe_identifier(m->app_id,HAIP_APP_ID_MAX))return HA_ERR_INVALID_ARGUMENT;
  if((m->type==HAIP_MSG_REQUEST||m->type==HAIP_MSG_EVENT) &&
     (!safe_identifier(m->service_id,HAIP_SERVICE_ID_MAX)||!safe_identifier(m->method,HAIP_METHOD_MAX)))return HA_ERR_INVALID_ARGUMENT;
  if((m->type==HAIP_MSG_REQUEST||m->type==HAIP_MSG_RESPONSE||m->type==HAIP_MSG_CANCEL||m->type==HAIP_MSG_ERROR) && m->request_id==0u)return HA_ERR_INVALID_ARGUMENT;
  if(m->type==HAIP_MSG_WELCOME && m->session_id==0u)return HA_ERR_INVALID_ARGUMENT;
  if(m->data_json_size>0u && m->data_json==NULL)return HA_ERR_INVALID_ARGUMENT;
  return HA_OK;
}

ha_status_t haip_message_encode(const haip_message_t *m,char *out,size_t cap,size_t *out_size) {
  size_t n=0u;
  const char *name;
  ha_status_t st;
  if(m==NULL||out==NULL||out_size==NULL||cap==0u)return HA_ERR_INVALID_ARGUMENT;
  *out_size=0u;
  st=validate_message(m); if(st!=HA_OK)return st;
  name=type_name(m->type);
  if(!append_text(out,cap,&n,"{\"v\":1,\"type\":\"")||!append_text(out,cap,&n,name)||!append_char(out,cap,&n,'"'))return HA_ERR_LIMIT;
  if(m->request_id!=0u) { if(!append_text(out,cap,&n,",\"id\":")||!append_u64(out,cap,&n,m->request_id))return HA_ERR_LIMIT; }
  if(m->session_id!=0u) { if(!append_text(out,cap,&n,",\"session\":")||!append_u64(out,cap,&n,m->session_id))return HA_ERR_LIMIT; }
  if(m->app_id[0]!='\0') { if(!safe_identifier(m->app_id,HAIP_APP_ID_MAX)||!append_text(out,cap,&n,",\"app\":\"")||!append_text(out,cap,&n,m->app_id)||!append_char(out,cap,&n,'"'))return HA_ERR_INVALID_ARGUMENT; }
  if(m->service_id[0]!='\0') { if(!safe_identifier(m->service_id,HAIP_SERVICE_ID_MAX)||!append_text(out,cap,&n,",\"service\":\"")||!append_text(out,cap,&n,m->service_id)||!append_char(out,cap,&n,'"'))return HA_ERR_INVALID_ARGUMENT; }
  if(m->method[0]!='\0') { if(!safe_identifier(m->method,HAIP_METHOD_MAX)||!append_text(out,cap,&n,",\"method\":\"")||!append_text(out,cap,&n,m->method)||!append_char(out,cap,&n,'"'))return HA_ERR_INVALID_ARGUMENT; }
  if(m->data_json_size>0u) {
    json_cursor_t c={m->data_json,m->data_json_size,0u,0u};
    if(!valid_utf8((const unsigned char *)m->data_json,m->data_json_size))return HA_ERR_INVALID_ARGUMENT;
    skip_ws(&c); if(!parse_value(&c))return HA_ERR_INVALID_ARGUMENT; skip_ws(&c);
    if(c.p!=c.n||!append_text(out,cap,&n,",\"data\":")||m->data_json_size>cap-n)return HA_ERR_LIMIT;
    memcpy(out+n,m->data_json,m->data_json_size); n+=m->data_json_size;
  }
  if(!append_char(out,cap,&n,'}'))return HA_ERR_LIMIT;
  *out_size=n;
  if(n<cap)out[n]='\0';
  return HA_OK;
}

ha_status_t haip_message_decode(const char *json,size_t size,haip_message_t *out) {
  json_cursor_t c;
  unsigned seen=0u;
  if(json==NULL||out==NULL||size==0u)return HA_ERR_INVALID_ARGUMENT;
  if(!valid_utf8((const unsigned char *)json,size))return HA_ERR_INVALID_ARGUMENT;
  memset(out,0,sizeof(*out)); c.s=json;c.n=size;c.p=0u;c.depth=0u;
  skip_ws(&c); if(c.p>=c.n||c.s[c.p++]!='{')return HA_ERR_INVALID_ARGUMENT;
  skip_ws(&c);
  while(c.p<c.n&&c.s[c.p]!='}') {
    char key[16];
    uint64_t number;
    const char *raw_start;
    size_t raw_size;
    unsigned bit;
    if(!copy_string(&c,key,sizeof(key)))return HA_ERR_INVALID_ARGUMENT;
    skip_ws(&c);if(c.p>=c.n||c.s[c.p++]!=':')return HA_ERR_INVALID_ARGUMENT;skip_ws(&c);
    if(strcmp(key,"v")==0)bit=1u;
    else if(strcmp(key,"type")==0)bit=2u;
    else if(strcmp(key,"id")==0)bit=4u;
    else if(strcmp(key,"session")==0)bit=8u;
    else if(strcmp(key,"app")==0)bit=16u;
    else if(strcmp(key,"service")==0)bit=32u;
    else if(strcmp(key,"method")==0)bit=64u;
    else if(strcmp(key,"data")==0)bit=128u;
    else return HA_ERR_INVALID_ARGUMENT;
    if ((seen & bit) != 0u) return HA_ERR_INVALID_ARGUMENT;
    seen |= bit;
    if(bit==1u) { if(!parse_number(&c,&number)||number!=HAIP_MESSAGE_VERSION)return HA_ERR_ABI_MISMATCH; }
    else if(bit==2u) { char type[16];if(!copy_string(&c,type,sizeof(type)))return HA_ERR_INVALID_ARGUMENT;out->type=parse_type(type);if(out->type==0)return HA_ERR_NOT_SUPPORTED; }
    else if(bit==4u||bit==8u) { if(!parse_number(&c,&number))return HA_ERR_INVALID_ARGUMENT;if(bit==4u)out->request_id=number;else out->session_id=number; }
    else if(bit==16u) { if(!copy_string(&c,out->app_id,sizeof(out->app_id))||!safe_identifier(out->app_id,HAIP_APP_ID_MAX))return HA_ERR_INVALID_ARGUMENT; }
    else if(bit==32u) { if(!copy_string(&c,out->service_id,sizeof(out->service_id))||!safe_identifier(out->service_id,HAIP_SERVICE_ID_MAX))return HA_ERR_INVALID_ARGUMENT; }
    else if(bit==64u) { if(!copy_string(&c,out->method,sizeof(out->method))||!safe_identifier(out->method,HAIP_METHOD_MAX))return HA_ERR_INVALID_ARGUMENT; }
    else {
      size_t begin=c.p;
      if(!parse_value(&c))return HA_ERR_INVALID_ARGUMENT;
      raw_start=json+begin;raw_size=c.p-begin;
      out->data_json=raw_start;out->data_json_size=raw_size;
    }
    skip_ws(&c);
    if(c.p<c.n&&c.s[c.p]=='}')break;
    if(c.p>=c.n||c.s[c.p++]!=',')return HA_ERR_INVALID_ARGUMENT;
    skip_ws(&c);
  }
  if(c.p>=c.n||c.s[c.p++]!='}')return HA_ERR_INVALID_ARGUMENT;
  skip_ws(&c);if(c.p!=c.n||(seen&3u)!=3u)return HA_ERR_INVALID_ARGUMENT;
  return validate_message(out);
}
