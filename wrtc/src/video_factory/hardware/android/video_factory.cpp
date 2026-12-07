//
// Created by Lauren on 15/09/24.
//

#ifdef IS_ANDROID
#include <wrtc/video_factory/hardware/android/video_factory.hpp>
#include <sdk/android/native_api/codecs/wrapper.h>
#include <sdk/android/native_api/jni/class_loader.h>
#include <sdk/android/native_api/jni/scoped_java_ref.h>

namespace android {
    static webrtc::ScopedJavaLocalRef<jobject> create_object(JNIEnv* env, const char* name) {
        const webrtc::ScopedJavaLocalRef<jclass> objectClass = webrtc::GetClass(env, name);
        // ReSharper disable once CppLocalVariableMayBeConst
        jmethodID constructor = env->GetMethodID(objectClass.obj(), "<init>", "()V");
        return webrtc::ScopedJavaLocalRef<>::Adopt(env, env->NewObject(objectClass.obj(), constructor));
    }

    std::unique_ptr<webrtc::VideoEncoderFactory> create_video_encoder_factory(JNIEnv* env) {
        const webrtc::ScopedJavaLocalRef<jclass> javaVideoCapturerModule = webrtc::GetClass(env, "io/github/pytgcalls/devices/JavaVideoCapturerModule");
        // ReSharper disable once CppLocalVariableMayBeConst
        jmethodID getEglContext = env->GetStaticMethodID(javaVideoCapturerModule.obj(), "getSharedEGLContext", "()Lorg/webrtc/EglBase$Context;");
        const auto eglContext = env->CallStaticObjectMethod(javaVideoCapturerModule.obj(), getEglContext);

        const webrtc::ScopedJavaLocalRef<jclass> factoryClass = webrtc::GetClass(env, "org/webrtc/DefaultVideoEncoderFactory");
        // ReSharper disable once CppLocalVariableMayBeConst
        jmethodID factoryConstructor = env->GetMethodID(factoryClass.obj(), "<init>", "(Lorg/webrtc/EglBase$Context;ZZ)V");
        const auto factoryObject = webrtc::ScopedJavaLocalRef<>::Adopt(
            env,
            env->NewObject(factoryClass.obj(), factoryConstructor, eglContext, false, true)
        );
        return webrtc::JavaToNativeVideoEncoderFactory(env, factoryObject.obj());
    }

    std::unique_ptr<webrtc::VideoDecoderFactory> create_video_decoder_factory(JNIEnv* env) {
        const webrtc::ScopedJavaLocalRef<jclass> javaVideoCapturerModule = webrtc::GetClass(env, "io/github/pytgcalls/devices/JavaVideoCapturerModule");
        // ReSharper disable once CppLocalVariableMayBeConst
        jmethodID getEglContext = env->GetStaticMethodID(javaVideoCapturerModule.obj(), "getSharedEGLContext", "()Lorg/webrtc/EglBase$Context;");
        const auto eglContext = env->CallStaticObjectMethod(javaVideoCapturerModule.obj(), getEglContext);

        const webrtc::ScopedJavaLocalRef<jclass> factoryClass = webrtc::GetClass(env, "org/webrtc/DefaultVideoDecoderFactory");
        // ReSharper disable once CppLocalVariableMayBeConst
        jmethodID factoryConstructor = env->GetMethodID(factoryClass.obj(), "<init>", "(Lorg/webrtc/EglBase$Context;)V");
        const auto factoryObject = webrtc::ScopedJavaLocalRef<>::Adopt(
            env,
            env->NewObject(factoryClass.obj(), factoryConstructor, eglContext)
        );
        return webrtc::JavaToNativeVideoDecoderFactory(env, factoryObject.obj());
    }

    std::unique_ptr<webrtc::VideoEncoderFactory> create_software_video_encoder_factory(JNIEnv* env) {
        return webrtc::JavaToNativeVideoEncoderFactory(env, create_object(env, "org/webrtc/SoftwareVideoEncoderFactory").obj());
    }

    std::unique_ptr<webrtc::VideoDecoderFactory> create_software_video_decoder_factory(JNIEnv* env) {
        return webrtc::JavaToNativeVideoDecoderFactory(env, create_object(env, "org/webrtc/SoftwareVideoDecoderFactory").obj());
    }
} // android
#endif
