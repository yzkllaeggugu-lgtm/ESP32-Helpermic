#include <jni.h>
#include <whisper.h>
#include <algorithm>
#include <atomic>
#include <chrono>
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
    JavaVM *vm = nullptr;
    jobject flag = nullptr;    // global reference for the cancellation flag
    jmethodID get = nullptr;
    jobject stage = nullptr;   // global AtomicInteger: coarse-grained native stage, no transcript
    jmethodID stage_set = nullptr;
    std::chrono::steady_clock::time_point deadline;
    std::atomic<bool> timed_out{false};
};

void set_stage(void *opaque, int stage) {
    auto *state = static_cast<Cancellation *>(opaque);
    if (!state || !state->stage || !state->stage_set) return;
    JNIEnv *env = nullptr;
    const auto status = state->vm->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6);
    bool attached = false;
    if (status == JNI_EDETACHED) {
#ifdef __ANDROID__
        if (state->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
#else
        if (state->vm->AttachCurrentThread(reinterpret_cast<void **>(&env), nullptr) != JNI_OK) return;
#endif
        attached = true;
    } else if (status != JNI_OK) return;
    env->CallVoidMethod(state->stage, state->stage_set, static_cast<jint>(stage));
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) state->vm->DetachCurrentThread();
}

bool should_abort(void *opaque);

bool encoder_begins(struct whisper_context *, struct whisper_state *, void *opaque) {
    set_stage(opaque, 20);
    return !should_abort(opaque);
}

void new_segment(struct whisper_context *, struct whisper_state *, int, void *opaque) {
    set_stage(opaque, 30);
}

void on_progress(struct whisper_context *, struct whisper_state *, int progress, void *opaque) {
    set_stage(opaque, 100 + std::clamp(progress, 0, 100));
}

bool should_abort(void *opaque) {
    auto *state = static_cast<Cancellation *>(opaque);
    if (std::chrono::steady_clock::now() >= state->deadline) {
        state->timed_out.store(true, std::memory_order_relaxed);
        return true;
    }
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
        JNIEnv *env, jobject, jlong handle, jfloatArray input, jint threads, jobject cancelled, jobject stage) {
    auto *context = reinterpret_cast<whisper_context *>(handle);
    if (!context || !input || !cancelled || !stage) {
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
    cancellation.stage = env->NewGlobalRef(stage);
    jclass flag_class = env->GetObjectClass(cancelled);
    cancellation.get = env->GetMethodID(flag_class, "get", "()Z");
    env->DeleteLocalRef(flag_class);
    jclass stage_class = env->GetObjectClass(stage);
    cancellation.stage_set = env->GetMethodID(stage_class, "set", "(I)V");
    env->DeleteLocalRef(stage_class);
    if (!cancellation.flag || !cancellation.stage || !cancellation.get || !cancellation.stage_set || env->ExceptionCheck()) {
        if (cancellation.flag) env->DeleteGlobalRef(cancellation.flag);
        if (cancellation.stage) env->DeleteGlobalRef(cancellation.stage);
        return nullptr;
    }
    // A native deadline is enforced from GGML's abort callback, independently
    // of the coroutine timeout, so slow/looping decoding does not run forever.
    const int duration_s = (length + WHISPER_SAMPLE_RATE - 1) / WHISPER_SAMPLE_RATE;
    const int deadline_s = std::clamp(35 + 3 * duration_s, 45, 130);
    cancellation.deadline = std::chrono::steady_clock::now() + std::chrono::seconds(deadline_s);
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
            params.single_segment = length <= WHISPER_SAMPLE_RATE * 12;
            // The default 1500-frame encoder context evaluates 30 seconds,
            // even when the recording is only 1 second long. On Android this
            // can dominate inference for tiny clips. Upstream whisper.cpp
            // recommends not going below 768 for reliable recognition.
            // 768 -> approx. 15 s, 1152 -> approx. 23 s.
            params.audio_ctx = length <= WHISPER_SAMPLE_RATE * 12 ? 768 :
                               length <= WHISPER_SAMPLE_RATE * 20 ? 1152 : 0;
            // whisper.cpp's defaults allow unlimited tokens and multiple temperature
            // fallback decodes. Both can take extremely long on short/noisy audio.
            // Limit a 1.4 s command to 32 tokens; preserve up to 166 tokens at 30 s.
            params.max_tokens = std::clamp(16 + 5 * duration_s, 32, 220);
            params.temperature_inc = 0.0f; // no repeated decoding at higher temperatures
            params.suppress_blank = true;
            params.encoder_begin_callback = encoder_begins;
            params.encoder_begin_callback_user_data = &cancellation;
            params.new_segment_callback = new_segment;
            params.new_segment_callback_user_data = &cancellation;
            params.progress_callback = on_progress;
            params.progress_callback_user_data = &cancellation;
            params.abort_callback = should_abort;
            params.abort_callback_user_data = &cancellation;
            set_stage(&cancellation, 10);
            const int status = whisper_full(context, params, samples.data(), length);
            if (cancellation.timed_out.load(std::memory_order_relaxed)) {
                fail(env, "Whisper не закончил распознавание за отведённое время. Попробуй модель Tiny или короткую запись.");
            } else if (should_abort(&cancellation)) {
                if (cancellation.timed_out.load(std::memory_order_relaxed))
                    fail(env, "Превышено время распознавания Whisper. Попробуй модель Tiny.");
                else result = env->NewStringUTF("");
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
    env->DeleteGlobalRef(cancellation.stage);
    return result;
}

extern "C" JNIEXPORT void JNICALL
Java_io_helpermic_companion_asr_NativeWhisper_destroy(JNIEnv *, jobject, jlong handle) {
    if (handle) whisper_free(reinterpret_cast<whisper_context *>(handle));
}
