/* SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Alexandru Balan
 * Observation tool: DYLD_INSERT_LIBRARIES interposer that logs every XPC message of connections named *mediaremote* / *tvremote* (and replies) to $XI_LOG.
 * Build on a Mac: clang -dynamiclib -o xi.dylib xi.c; codesign -s - xi.dylib (SIP off or a binary without the hardened runtime). */

#include <xpc/xpc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <Block.h>
#define INTERPOSE(r,x) __attribute__((used)) static struct{const void*a;const void*b;} _ip_##x __attribute__((section("__DATA,__interpose"))) = {(const void*)(unsigned long)&x,(const void*)(unsigned long)&r}
static FILE *lg(void){static FILE*f;if(!f){const char*p=getenv("XI_LOG");f=fopen(p?p:"/tmp/xi.log","a");setvbuf(f,0,_IONBF,0);}return f;}
static void dump(xpc_object_t o,const char*key,int ind){
  FILE*f=lg();for(int i=0;i<ind;i++)fputs("  ",f);
  if(key)fprintf(f,"%s = ",key);
  xpc_type_t t=xpc_get_type(o);
  if(t==XPC_TYPE_DICTIONARY){fprintf(f,"dict(%zu)\n",xpc_dictionary_get_count(o));
    xpc_dictionary_apply(o,^bool(const char*k,xpc_object_t v){dump(v,k,ind+1);return true;});}
  else if(t==XPC_TYPE_ARRAY){fprintf(f,"array(%zu)\n",xpc_array_get_count(o));
    xpc_array_apply(o,^bool(size_t i,xpc_object_t v){char b[32];snprintf(b,32,"[%zu]",i);dump(v,b,ind+1);return true;});}
  else if(t==XPC_TYPE_DATA){size_t n=xpc_data_get_length(o);fprintf(f,"data(%zu) ",n);const unsigned char*p=xpc_data_get_bytes_ptr(o);for(size_t i=0;i<n&&i<4096;i++)fprintf(f,"%02x",p[i]);fputc('\n',f);}
  else if(t==XPC_TYPE_STRING)fprintf(f,"string \"%s\"\n",xpc_string_get_string_ptr(o));
  else if(t==XPC_TYPE_INT64)fprintf(f,"int64 %lld\n",xpc_int64_get_value(o));
  else if(t==XPC_TYPE_UINT64)fprintf(f,"uint64 0x%llx\n",xpc_uint64_get_value(o));
  else if(t==XPC_TYPE_BOOL)fprintf(f,"bool %d\n",xpc_bool_get_value(o));
  else if(t==XPC_TYPE_DOUBLE)fprintf(f,"double %g\n",xpc_double_get_value(o));
  else if(t==XPC_TYPE_ERROR){char*d=xpc_copy_description(o);fprintf(f,"error %s\n",d);free(d);}
  else {char*d=xpc_copy_description(o);fprintf(f,"%s\n",d);free(d);}
}
#include <pthread.h>
static void msg2(const char*dir,xpc_connection_t c,xpc_object_t m);
static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER;
static void msg(const char*dir,xpc_connection_t c,xpc_object_t m){
  const char*nm=c?xpc_connection_get_name(c):0; if(!nm||(!strstr(nm,"mediaremote")&&!strstr(nm,"tvremote")&&!getenv("XI_ALL")))return;
  pthread_mutex_lock(&mu);msg2(dir,c,m);pthread_mutex_unlock(&mu);}
static void msg2(const char*dir,xpc_connection_t c,xpc_object_t m){FILE*f=lg();fprintf(f,"== %s conn=%p name=%s pid=%d\n",dir,c,c?(xpc_connection_get_name(c)?xpc_connection_get_name(c):"-"):"-",getpid());dump(m,0,1);}
static void my_send(xpc_connection_t c,xpc_object_t m){msg("SEND",c,m);xpc_connection_send_message(c,m);}
static void my_swr(xpc_connection_t c,xpc_object_t m,dispatch_queue_t q,xpc_handler_t h){msg("SEND+REPLY",c,m);
  uint64_t rid=xpc_dictionary_get_uint64(m,"MRXPC_MESSAGE_ID_KEY");char tag[64];snprintf(tag,64,"REPLY-to-%llx",rid);char*tg=strdup(tag);
  xpc_handler_t h2=h?Block_copy(^(xpc_object_t r){msg(tg,c,r);h(r);}):NULL;xpc_connection_send_message_with_reply(c,m,q,h2);}
static xpc_object_t my_sync(xpc_connection_t c,xpc_object_t m){msg("SEND+SYNC",c,m);xpc_object_t r=xpc_connection_send_message_with_reply_sync(c,m);msg("SYNCREPLY",c,r);return r;}
static xpc_connection_t my_create(const char*n,dispatch_queue_t q,uint64_t fl){fprintf(lg(),"== CREATE_MACH_SERVICE %s flags=%llu\n",n,fl);return xpc_connection_create_mach_service(n,q,fl);}
static void my_seh(xpc_connection_t c,xpc_handler_t h){xpc_handler_t h2=Block_copy(^(xpc_object_t e){msg("EVENT",c,e);h(e);});xpc_connection_set_event_handler(c,h2);}
INTERPOSE(xpc_connection_send_message,my_send);
INTERPOSE(xpc_connection_send_message_with_reply,my_swr);
INTERPOSE(xpc_connection_send_message_with_reply_sync,my_sync);
INTERPOSE(xpc_connection_create_mach_service,my_create);
INTERPOSE(xpc_connection_set_event_handler,my_seh);
