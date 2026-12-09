#include <android/log.h>
#include <fcntl.h>
#include <jni.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <string>
#include <vector>

#include "sentencepiece_lite.h"

#define JNI_METHOD(name) Java_com_albus_albusair_ordobyharry_data_repository_tokenizer_SentencePieceProcessor_##name
#define LOG_ERROR(...) __android_log_print(ANDROID_LOG_ERROR, "SentencePieceJni", __VA_ARGS__)

using sentencepiece::lite::SentencePieceLiteProcessor;
using sentencepiece::lite::StatusCode;

namespace {

// The processor reads the model in place, so it must be deleted before the model is unmapped.
struct Handle {
    void* model = nullptr;
    size_t modelSize = 0;
    SentencePieceLiteProcessor* processor = nullptr;

    ~Handle() {
        delete processor;
        if (model) munmap(model, modelSize);
    }
};

Handle* toHandle(jlong handle) {
    return reinterpret_cast<Handle*>(handle);
}

std::string toString(JNIEnv* env, jstring value) {
    const char* chars = env->GetStringUTFChars(value, nullptr);
    std::string result(chars);
    env->ReleaseStringUTFChars(value, chars);
    return result;
}

bool mapModel(Handle* handle, const std::string& path) {
    int fileDescriptor = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fileDescriptor < 0) {
        LOG_ERROR("Failed to open model: %s", strerror(errno));
        return false;
    }

    struct stat fileStat {};
    if (fstat(fileDescriptor, &fileStat) != 0) {
        LOG_ERROR("Failed to stat model: %s", strerror(errno));
        close(fileDescriptor);
        return false;
    }

    size_t modelSize = static_cast<size_t>(fileStat.st_size);
    void* model = mmap(nullptr, modelSize, PROT_READ, MAP_PRIVATE, fileDescriptor, 0);
    close(fileDescriptor);
    if (model == MAP_FAILED) {
        LOG_ERROR("Failed to mmap model: %s", strerror(errno));
        return false;
    }

    handle->model = model;
    handle->modelSize = modelSize;
    return true;
}

}  // namespace

extern "C" JNIEXPORT jlong JNICALL JNI_METHOD(construct)(JNIEnv*, jobject) {
    return reinterpret_cast<jlong>(new Handle());
}

extern "C" JNIEXPORT void JNICALL JNI_METHOD(destroy)(JNIEnv*, jobject, jlong handle) {
    delete toHandle(handle);
}

extern "C" JNIEXPORT jboolean JNICALL JNI_METHOD(load)(JNIEnv* env, jobject, jlong jhandle, jstring modelPath) {
    Handle* handle = toHandle(jhandle);
    if (handle->processor) {
        LOG_ERROR("Model already loaded");
        return JNI_FALSE;
    }
    if (!mapModel(handle, toString(env, modelPath))) return JNI_FALSE;

    handle->processor = new SentencePieceLiteProcessor(
            std::string_view(static_cast<const char*>(handle->model), handle->modelSize));
    StatusCode status = handle->processor->status();
    if (status != StatusCode::kOk) {
        LOG_ERROR("Failed to load model: status %d", static_cast<int>(status));
        return JNI_FALSE;
    }
    return JNI_TRUE;
}

extern "C" JNIEXPORT jintArray JNICALL JNI_METHOD(encode)(JNIEnv* env, jobject, jlong jhandle, jstring input) {
    Handle* handle = toHandle(jhandle);
    std::vector<int> ids;
    StatusCode status = handle->processor
            ? handle->processor->Encode(toString(env, input), &ids)
            : StatusCode::kFailedPrecondition;
    if (status != StatusCode::kOk) {
        LOG_ERROR("Failed to encode: status %d", static_cast<int>(status));
        return env->NewIntArray(0);
    }

    jintArray array = env->NewIntArray(static_cast<jsize>(ids.size()));
    env->SetIntArrayRegion(array, 0, static_cast<jsize>(ids.size()), ids.data());
    return array;
}

extern "C" JNIEXPORT jstring JNICALL JNI_METHOD(decode)(JNIEnv* env, jobject, jlong jhandle, jintArray ids) {
    Handle* handle = toHandle(jhandle);
    jsize count = env->GetArrayLength(ids);
    std::vector<int> idsVector(count);
    env->GetIntArrayRegion(ids, 0, count, idsVector.data());

    std::string text;
    StatusCode status = handle->processor
            ? handle->processor->Decode(sentencepiece::lite::Span<const int>(idsVector.data(), idsVector.size()), &text)
            : StatusCode::kFailedPrecondition;
    if (status != StatusCode::kOk) {
        LOG_ERROR("Failed to decode: status %d", static_cast<int>(status));
        return env->NewStringUTF("");
    }
    return env->NewStringUTF(text.c_str());
}
