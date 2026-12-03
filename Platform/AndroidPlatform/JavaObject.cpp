//
// Created by Roman on 5/28/2024.
//

#include <cassert>

#include "JavaObject.h"
#include "nsLib/log.h"

namespace {
class ScopedJniEnv {
public:
    explicit ScopedJniEnv(JavaVM *vm) : _vm(vm) {
        if (!_vm) return;
        const jint status = _vm->GetEnv(reinterpret_cast<void **>(&_env), JNI_VERSION_1_6);
        if (status == JNI_EDETACHED) {
            if (_vm->AttachCurrentThread(&_env, nullptr) == JNI_OK) {
                _attached = true;
            } else {
                _env = nullptr;
            }
        } else if (status != JNI_OK) {
            _env = nullptr;
        }
    }

    ~ScopedJniEnv() {
        if (_attached) {
            _vm->DetachCurrentThread();
        }
    }

    JNIEnv *Get() const { return _env; }

private:
    JavaVM *_vm;
    JNIEnv *_env = nullptr;
    bool _attached = false;
};

bool ClearJavaException(JNIEnv *env, const char *methodName) {
    if (!env->ExceptionCheck()) {
        return false;
    }
    env->ExceptionDescribe();
    env->ExceptionClear();
    Log::Error("Java exception while calling '%s'", methodName);
    assert(false && "Required Java method raised an exception or could not be resolved");
    return true;
}

class LocalClass {
public:
    LocalClass(JNIEnv *env, jobject object) : _env(env), _class(env->GetObjectClass(object)) {}
    ~LocalClass() {
        if (_class) {
            _env->DeleteLocalRef(_class);
        }
    }
    jclass Get() const { return _class; }

private:
    JNIEnv *_env;
    jclass _class;
};

jmethodID FindMethod(
        JNIEnv *env, jobject object, const char *name, const char *signature) {
    if (!env || !object) {
        Log::Error("JNI environment or object is unavailable for method '%s'", name);
        assert(false && "Required Java method has no JNI environment or object");
        return nullptr;
    }

    LocalClass cls(env, object);
    if (!cls.Get()) {
        ClearJavaException(env, name);
        Log::Error("Can't get the Java object class for method '%s'", name);
        assert(false && "Required Java method has no object class");
        return nullptr;
    }

    const jmethodID method = env->GetMethodID(cls.Get(), name, signature);
    if (ClearJavaException(env, name) || !method) {
        Log::Error("Can't find Java method '%s' with signature '%s'", name, signature);
        assert(false && "Required Java method is missing");
        return nullptr;
    }
    return method;
}
}

JavaObject::JavaObject(jobject object, JavaVM *vm) : _object(nullptr), _vm(vm) {
    ScopedJniEnv scopedEnv(_vm);
    if (JNIEnv *env = scopedEnv.Get()) {
        _object = env->NewGlobalRef(object);
    }
    if (!_object) {
        Log::Error("Can't create a global reference to the Android activity");
    }
}

JavaObject::~JavaObject() {
    if (!_object) {
        return;
    }
    ScopedJniEnv scopedEnv(_vm);
    if (JNIEnv *env = scopedEnv.Get()) {
        env->DeleteGlobalRef(_object);
    }
}

bool JavaObject::CallBoolean(const char *name) const {
    ScopedJniEnv scopedEnv(_vm);
    auto *env = scopedEnv.Get();
    const auto method = FindMethod(env, _object, name, "()Z");
    if (!method) {
        return false;
    }

    const auto result = env->CallBooleanMethod(_object, method);
    if (ClearJavaException(env, name)) return false;
    return result == JNI_TRUE;
}

bool JavaObject::CallBooleanStringArray(
        const char *name, const char *value,
        const std::vector<std::string> &values) const {
    ScopedJniEnv scopedEnv(_vm);
    auto *env = scopedEnv.Get();
    const auto method = FindMethod(
            env, _object, name, "(Ljava/lang/String;[Ljava/lang/String;)Z");
    if (!method) {
        return false;
    }

    const auto javaValue = env->NewStringUTF(value ? value : "");
    if (ClearJavaException(env, name) || !javaValue) {
        assert(false && "Can't create a Java string argument");
        return false;
    }

    const auto stringClass = env->FindClass("java/lang/String");
    if (ClearJavaException(env, name) || !stringClass) {
        env->DeleteLocalRef(javaValue);
        assert(false && "Can't resolve java.lang.String for an argument");
        return false;
    }

    jobjectArray javaValues = env->NewObjectArray(
            static_cast<jsize>(values.size()), stringClass, nullptr);
    if (ClearJavaException(env, name) || !javaValues) {
        env->DeleteLocalRef(javaValue);
        env->DeleteLocalRef(stringClass);
        assert(false && "Can't create a Java array argument");
        return false;
    }

    bool valid = true;
    for (jsize i = 0; i < static_cast<jsize>(values.size()); ++i) {
        jstring item = env->NewStringUTF(values[static_cast<size_t>(i)].c_str());
        if (ClearJavaException(env, name) || !item) {
            assert(false && "Can't create a Java string array item");
            valid = false;
            break;
        }
        env->SetObjectArrayElement(javaValues, i, item);
        env->DeleteLocalRef(item);
        if (ClearJavaException(env, name)) {
            valid = false;
            break;
        }
    }

    auto result = false;
    if (valid) {
        result = env->CallBooleanMethod(_object, method, javaValue, javaValues) == JNI_TRUE;
        valid = !ClearJavaException(env, name);
    }

    env->DeleteLocalRef(javaValues);
    env->DeleteLocalRef(javaValue);
    env->DeleteLocalRef(stringClass);
    return valid && result;
}

void JavaObject::CallVoidString(const char *name, const char *value) const {
    ScopedJniEnv scopedEnv(_vm);
    auto *env = scopedEnv.Get();
    const auto method = FindMethod(env, _object, name, "(Ljava/lang/String;)V");
    if (!method) return;

    const auto javaValue = env->NewStringUTF(value ? value : "");
    if (ClearJavaException(env, name) || !javaValue) {
        assert(false && "Can't create a Java string argument");
        return;
    }
    env->CallVoidMethod(_object, method, javaValue);
    env->DeleteLocalRef(javaValue);
    ClearJavaException(env, name);
}

void JavaObject::CallVoidStrings(
        const char *name, const char *first, const char *second) const {
    ScopedJniEnv scopedEnv(_vm);
    auto *env = scopedEnv.Get();
    const auto method = FindMethod(
            env, _object, name, "(Ljava/lang/String;Ljava/lang/String;)V");
    if (!method) return;

    const auto javaFirst = env->NewStringUTF(first ? first : "");
    if (ClearJavaException(env, name) || !javaFirst) {
        assert(false && "Can't create the first Java string argument");
        return;
    }
    const auto javaSecond = env->NewStringUTF(second ? second : "");
    if (ClearJavaException(env, name) || !javaSecond) {
        env->DeleteLocalRef(javaFirst);
        assert(false && "Can't create the second Java string argument");
        return;
    }
    env->CallVoidMethod(_object, method, javaFirst, javaSecond);
    env->DeleteLocalRef(javaFirst);
    env->DeleteLocalRef(javaSecond);
    ClearJavaException(env, name);
}
