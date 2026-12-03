//
// Created by Roman on 5/28/2024.
//

#pragma once

#include "AndroidCommon.h"
#include <string>
#include <vector>

class JavaObject {
public:
    typedef nsSmartPtr<JavaObject> sp_t;

    JavaObject(jobject object, JavaVM *vm);
    ~JavaObject();

    bool CallBoolean(const char *name) const;
    bool CallBooleanStringArray(const char *name, const char *value,
                                const std::vector<std::string> &values) const;
    void CallVoidString(const char *name, const char *value) const;
    void CallVoidStrings(const char *name, const char *first, const char *second) const;

private:
    jobject _object;
    JavaVM *_vm;
};
