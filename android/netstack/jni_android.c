#include <jni.h>
#include <stdlib.h>
#include "_cgo_export.h"

static JavaVM *vm;
static jclass service;
static jmethodID owner, protect;

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *jvm, void *reserved) {
    JNIEnv *env = NULL;
    vm = jvm;
    if ((*vm)->GetEnv(vm,(void**)&env,JNI_VERSION_1_6)!=JNI_OK) return JNI_ERR;
    jclass local = (*env)->FindClass(env,"com/halfkite/kwifi/AppVpn");
    if (!local) return JNI_ERR;
    service = (*env)->NewGlobalRef(env,local);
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
