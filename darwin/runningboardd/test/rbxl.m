// SPDX-License-Identifier: BSD-2-Clause
// rbxl: DYLD_INSERT_LIBRARIES for rbcli: RBS_SERVICE names the service instead of com.apple.runningboard; RBS_WIRE=<file> logs every message.
// SPDX-License-Identifier: BSD-2-Clause
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <objc/message.h>
#include <xpc/xpc.h>
#include <dlfcn.h>
#include <spawn.h>
#include <signal.h>
static FILE *wire; __attribute__((constructor)) static void op(void){const char*p=getenv("RBS_WIRE"); if(p)wire=fopen(p,"a");}
static void put(const char *t, xpc_object_t o){ if(!wire)return; char*d=o?xpc_copy_description(o):0; fprintf(wire,"%s %s\n",t,d?d:"(null)"); free(d); if(o&&xpc_get_type(o)==XPC_TYPE_DICTIONARY){size_t n;const void*p=xpc_dictionary_get_data(o,"bsx_archive",&n); if(p){static int k; char f[64]; sprintf(f,"/tmp/rbxl-%d.bpl",k++); FILE*g=fopen(f,"w"); if(g){fwrite(p,1,n,g);fclose(g);} fprintf(wire,"ARCHIVE %s\n",f);} } fflush(wire);}
static int rbs(xpc_object_t m){return xpc_get_type(m)==XPC_TYPE_DICTIONARY && xpc_dictionary_get_string(m,"rbs_selector");}
static xpc_connection_t my_create(const char*n,dispatch_queue_t q,uint64_t f){const char*s=getenv("RBS_SERVICE"); if(s&&n&&!strcmp(n,"com.apple.runningboard")){n=s;f=0;} return xpc_connection_create_mach_service(n,q,f);}
static xpc_object_t my_sync(xpc_connection_t c,xpc_object_t m){int r=rbs(m); if(r)put("REQ",m); xpc_object_t x=xpc_connection_send_message_with_reply_sync(c,m); if(r)put("REP",x); return x;}
static void my_async(xpc_connection_t c,xpc_object_t m,dispatch_queue_t q,xpc_handler_t h){int r=rbs(m); if(r)put("REQa",m); xpc_connection_send_message_with_reply(c,m,q,^(xpc_object_t x){if(r)put("REPa",x); if(h)h(x);});}
static void my_send(xpc_connection_t c,xpc_object_t m){if(rbs(m))put("SEND",m); xpc_connection_send_message(c,m);}
static void my_handler(xpc_connection_t c,xpc_handler_t h){xpc_connection_set_event_handler(c,^(xpc_object_t e){if(rbs(e))put("IN",e); h(e);});}
__attribute__((used)) static struct{const void*n,*o;}ip[] __attribute__((section("__DATA,__interpose")))={
{(void*)my_create,(void*)xpc_connection_create_mach_service},{(void*)my_sync,(void*)xpc_connection_send_message_with_reply_sync},
{(void*)my_async,(void*)xpc_connection_send_message_with_reply},{(void*)my_send,(void*)xpc_connection_send_message},{(void*)my_handler,(void*)xpc_connection_set_event_handler}};
