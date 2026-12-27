#pragma once
typedef void *jobject; typedef jobject jclass, jstring, jobjectArray; typedef struct M *jmethodID; typedef int jint;
struct JNIEnv { jclass GetObjectClass(jobject); jmethodID GetMethodID(jclass, const char *, const char *); jstring NewStringUTF(const char *); jint CallIntMethod(jobject, jmethodID, ...); void CallVoidMethod(jobject, jmethodID, ...); void DeleteLocalRef(jobject); jobjectArray NewObjectArray(int, jclass, jobject); jclass FindClass(const char *); void SetObjectArrayElement(jobjectArray, int, jobject); bool ExceptionCheck(); void ExceptionDescribe(); void ExceptionClear(); };
struct JavaVM { jint AttachCurrentThread(JNIEnv **, void *); jint DetachCurrentThread(); };
