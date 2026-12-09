#include <jni.h>
#include <whisper.h>
#include <algorithm>
#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <vector>

namespace {
void fail(JNIEnv *env, const char *message) {
    if (!env->ExceptionCheck()) env->ThrowNew(env->FindClass("java/lang/IllegalStateException"), message);
}

// Models and transcripts are private; do not write whisper decoder output to logcat.
void discard_log(ggml_log_level, const char *, void *) {}

struct Cancellation {
    JavaVM *vm;
    jobject flag; // global reference, safe if ggml invokes the callback from a worker thread
    jmethodID get;
};

bool should_abort(void *opaque) {
    auto *state = static_cast<Cancellation *>(opaque);
    JNIEnv *env = nullptr;
    const auto status = state->vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6);
    bool attached = false;
    if (status == JNI_EDETACHED) {
#ifdef __ANDROID__
        if (state->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return true;
#else
        if (state->vm->AttachCurrentThread(reinterpret_cast<void **>(&env), nullptr) != JNI_OK) return true;
#endif
        attached = true;
    } else if (status != JNI_OK) return true;
    const bool stop = env->CallBooleanMethod(state->flag, state->get) == JNI_TRUE;
    bool failed = env->ExceptionCheck();
    if (failed) env->ExceptionClear();
    if (attached) state->vm->DetachCurrentThread();
    return stop || failed;
}
}

extern "C" JNIEXPORT jlong JNICALL
Java_io_helpermic_companion_asr_NativeWhisper_create(JNIEnv *env, jobject, jstring path) {
    const char *filename = env->GetStringUTFChars(path, nullptr);
    if (!filename) return 0;
    whisper_context *context = nullptr;
    try {
        whisper_log_set(discard_log, nullptr);
        auto params = whisper_context_default_params();
        params.use_gpu = false;
        params.flash_attn = false;
        context = whisper_init_from_file_with_params(filename, params);
    } catch (const std::exception &) {
        fail(env, "Не удалось загрузить модель распознавания");
    } catch (...) {
        fail(env, "Ошибка инициализации движка распознавания");
    }
    env->ReleaseStringUTFChars(path, filename);
    return reinterpret_cast<jlong>(context);
}

extern "C" JNIEXPORT jstring JNICALL
Java_io_helpermic_companion_asr_NativeWhisper_transcribe(
        JNIEnv *env, jobject, jlong handle, jfloatArray input, jint threads, jobject cancelled) {
    auto *context = reinterpret_cast<whisper_context *>(handle);
    if (!context || !input || !cancelled) {
        fail(env, "Движок распознавания не готов");
        return nullptr;
    }
    const auto length = env->GetArrayLength(input);
    if (length < WHISPER_SAMPLE_RATE / 4 || length > WHISPER_SAMPLE_RATE * 30) {
        fail(env, "Неверная длительность записи");
        return nullptr;
    }
    Cancellation cancellation{};
    env->GetJavaVM(&cancellation.vm);
    cancellation.flag = env->NewGlobalRef(cancelled);
    jclass flag_class = env->GetObjectClass(cancelled);
    cancellation.get = env->GetMethodID(flag_class, "get", "()Z");
    env->DeleteLocalRef(flag_class);
    if (!cancellation.flag || !cancellation.get || env->ExceptionCheck()) {
        if (cancellation.flag) env->DeleteGlobalRef(cancellation.flag);
        return nullptr;
    }
    jstring result = nullptr;
    try {
        std::vector<float> samples(static_cast<size_t>(length));
        env->GetFloatArrayRegion(input, 0, length, samples.data());
        if (!env->ExceptionCheck()) {
            auto params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
            params.n_threads = std::clamp(static_cast<int>(threads), 1, 4);
            params.translate = false;
            params.language = "ru";
            params.detect_language = false;
            params.no_context = true;
            params.no_timestamps = true;
            params.print_realtime = false;
            params.print_progress = false;
            params.print_timestamps = false;
            params.print_special = false;
            params.suppress_nst = true;
            params.greedy.best_of = 1;
            params.abort_callback = should_abort;
            params.abort_callback_user_data = &cancellation;
            const int status = whisper_full(context, params, samples.data(), length);
            if (should_abort(&cancellation)) {
                result = env->NewStringUTF("");
            } else if (status != 0) {
                fail(env, "Ошибка распознавания речи");
            } else {
                std::string text;
                const int count = whisper_full_n_segments(context);
                for (int i = 0; i < count; ++i) {
                    const char *segment = whisper_full_get_segment_text(context, i);
                    if (segment) text += segment;
                    if (text.size() > 12000) break;
                }
                // Construct a Java string through UTF-8 bytes: NewStringUTF uses modified UTF-8,
                // which does not safely handle all supplementary Unicode produced by the model.
                jbyteArray utf8 = env->NewByteArray(static_cast<jsize>(text.size()));
                if (utf8) {
                    env->SetByteArrayRegion(utf8, 0, static_cast<jsize>(text.size()), reinterpret_cast<const jbyte *>(text.data()));
                    jclass string_class = env->FindClass("java/lang/String");
                    jmethodID constructor = env->GetMethodID(string_class, "<init>", "([BLjava/lang/String;)V");
                    jstring charset = env->NewStringUTF("UTF-8");
                    if (!env->ExceptionCheck()) result = static_cast<jstring>(env->NewObject(string_class, constructor, utf8, charset));
                    env->DeleteLocalRef(charset);
                    env->DeleteLocalRef(string_class);
                    env->DeleteLocalRef(utf8);
                }
            }
        }
    } catch (const std::exception &) {
        fail(env, "Не хватает памяти для распознавания");
    } catch (...) {
        fail(env, "Ошибка движка распознавания");
    }
    env->DeleteGlobalRef(cancellation.flag);
    return result;
}

extern "C" JNIEXPORT void JNICALL
Java_io_helpermic_companion_asr_NativeWhisper_destroy(JNIEnv *, jobject, jlong handle) {
    if (handle) whisper_free(reinterpret_cast<whisper_context *>(handle));
}
