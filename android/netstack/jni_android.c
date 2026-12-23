#include <jni.h>
#include <stdlib.h>
#include <string.h>
#include "_cgo_export.h"

static JavaVM *vm;
static jclass service;
static jclass sharing;
static jmethodID storage;
static jmethodID owner, protect;

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *jvm, void *reserved) {
    JNIEnv *env = NULL;
    vm = jvm;
    if ((*vm)->GetEnv(vm,(void**)&env,JNI_VERSION_1_6)!=JNI_OK) return JNI_ERR;
    jclass local = (*env)->FindClass(env,"com/halfkite/kwifi/AppVpn");
    if (!local) return JNI_ERR;
    service = (*env)->NewGlobalRef(env,local);
    local=(*env)->FindClass(env,"com/halfkite/kwifi/FileShareService");
    if(!local)return JNI_ERR;
    sharing=(*env)->NewGlobalRef(env,local);
    storage=(*env)->GetStaticMethodID(env,sharing,"storage","([B)[B");
    if(!storage)return JNI_ERR;
    owner = (*env)->GetStaticMethodID(env,service,"owner","(ILjava/lang/String;ILjava/lang/String;I)I");
    protect = (*env)->GetStaticMethodID(env,service,"protectSocket","(I)Z");
    return service && owner && protect ? JNI_VERSION_1_6 : JNI_ERR;
}
static JNIEnv *attach(int *detach) {
    JNIEnv *env = NULL;
    *detach = (*vm)->GetEnv(vm,(void**)&env,JNI_VERSION_1_6)==JNI_EDETACHED;
    if (*detach && (*vm)->AttachCurrentThread(vm,&env,NULL)!=JNI_OK) return NULL;
    return env;
}
int resolveOwner(int proto, const char *src, int sp, const char *dst, int dp) {
    int detach;
    JNIEnv *env=attach(&detach);
    if (!env) return -1;
    jstring a=(*env)->NewStringUTF(env,src), b=(*env)->NewStringUTF(env,dst);
    jint uid=(*env)->CallStaticIntMethod(env,service,owner,proto,a,sp,b,dp);
    (*env)->DeleteLocalRef(env,a);
    (*env)->DeleteLocalRef(env,b);
    if (detach) (*vm)->DetachCurrentThread(vm);
    return uid;
}
static jbyteArray bytes(JNIEnv *env,const char *s){
    jsize n=(jsize)strlen(s);
    jbyteArray a=(*env)->NewByteArray(env,n);
    if(a)(*env)->SetByteArrayRegion(env,a,0,n,(const jbyte*)s);
    return a;
}
static char* chars(JNIEnv *env,jbyteArray a){
    jsize n=(*env)->GetArrayLength(env,a);
    char *s=calloc((size_t)n+1,1);
    if(s)(*env)->GetByteArrayRegion(env,a,0,n,(jbyte*)s);
    return s;
}
char* shareStorage(char *raw){
    int detach;
    JNIEnv *env=attach(&detach);
    if(!env)return NULL;
    jbyteArray req=bytes(env,raw);
    jbyteArray reply=req?(*env)->CallStaticObjectMethod(env,sharing,storage,req):NULL;
    if((*env)->ExceptionCheck(env)){(*env)->ExceptionClear(env);reply=NULL;}
    char *out=reply?chars(env,reply):NULL;
    if(req)(*env)->DeleteLocalRef(env,req);
    if(reply)(*env)->DeleteLocalRef(env,reply);
    if(detach)(*vm)->DetachCurrentThread(vm);
    return out;
}
JNIEXPORT jbyteArray JNICALL Java_com_halfkite_kwifi_FileShareService_command(JNIEnv *env,jclass cls,jbyteArray data){
    char *raw=chars(env,data);
    if(!raw)return NULL;
    char *out=kwShare(raw);
    free(raw);
    jbyteArray result=bytes(env,out);
    free(out);
    return result;
}
int protectSocket(int fd) {
    int detach;
    JNIEnv *env=attach(&detach);
    if (!env) return 0;
    int ok=(*env)->CallStaticBooleanMethod(env,service,protect,fd);
    if (detach) (*vm)->DetachCurrentThread(vm);
    return ok;
}
JNIEXPORT jint JNICALL Java_com_halfkite_kwifi_AppVpn_startEngine(JNIEnv *env,jclass cls,jint fd,jstring json) {
    const char *raw=(*env)->GetStringUTFChars(env,json,NULL);
    if (!raw) return 5;
    int code=kwStart(fd,(char*)raw);
    (*env)->ReleaseStringUTFChars(env,json,raw);
    return code;
}
JNIEXPORT void JNICALL Java_com_halfkite_kwifi_AppVpn_stopEngine(JNIEnv *env,jclass cls) {
    kwStop();
}
JNIEXPORT jstring JNICALL Java_com_halfkite_kwifi_AppVpn_stats(JNIEnv *env,jclass cls) {
    char *s=kwStats();
    jstring out=(*env)->NewStringUTF(env,s);
    free(s);
    return out;
}
