/*
 * JNI Native Method Interface
 * Windows platform dependent definitions
 */

#ifndef _JAVASOFT_JNI_MD_H_
#define _JAVASOFT_JNI_MD_H_

#ifndef JNIEXPORT
  #define JNIEXPORT __declspec(dllexport)
#endif
#ifndef JNIIMPORT
  #define JNIIMPORT __declspec(dllimport)
#endif
#ifndef JNICALL
  #define JNICALL __stdcall
#endif

typedef __int32 jint;
typedef __int64 jlong;
typedef signed char jbyte;

#endif /* !_JAVASOFT_JNI_MD_H_ */
