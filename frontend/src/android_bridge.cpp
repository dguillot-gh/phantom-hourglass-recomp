// Android only: the on-screen pad's calls into the game (com.strecomp.st.StInput). (The program's output goes to
// logcat and log.txt: log_file.cpp.)
#ifdef __ANDROID__
#include <android/log.h>
#include <jni.h>

#include <algorithm>

#include "pad_input.hpp"

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetButtons(JNIEnv*, jclass, jint held) {
    const uint32_t was = ntr::pad::held.exchange(uint32_t(held));
    ntr::pad::pressed.fetch_or(uint32_t(held) & ~was);  // (a press, kept even if let go before the next frame)
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetMic(JNIEnv*, jclass, jboolean on) {
    ntr::pad::blow.store(on != JNI_FALSE);
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetMicSample(JNIEnv*, jclass, jboolean on) {
    ntr::pad::blow_sample.store(on != JNI_FALSE);
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetLid(JNIEnv*, jclass, jboolean closed) {
    ntr::pad::lid.store(closed != JNI_FALSE);
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeShowScreen(JNIEnv*, jclass, jint layout) {
    ntr::pad::show.store(int(layout));
}

extern "C" JNIEXPORT jint JNICALL Java_com_strecomp_st_StInput_nativeMapOffset(JNIEnv*, jclass) {
    return jint(ntr::pad::map_dy.load());
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_strecomp_st_StInput_nativeMapHidden(JNIEnv*, jclass) {
    return ntr::pad::map_hidden.load() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetMap(JNIEnv*, jclass, jint x, jint y, jint w, jint h) {
    ntr::pad::map_x.store(int(x));
    ntr::pad::map_y.store(int(y));
    ntr::pad::map_h.store(int(h));
    ntr::pad::map_w.store(int(w));
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetSmooth(JNIEnv*, jclass, jboolean on) {
    ntr::pad::smooth.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetHdText(JNIEnv*, jclass, jboolean on) {
    ntr::pad::hd_text.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetSubtitles(JNIEnv*, jclass, jboolean on) {
    ntr::pad::subtitles.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetPadMode(JNIEnv*, jclass, jint mode) {
    ntr::pad::pad_mode.store(mode >= 0 && mode <= 2 ? mode : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetPadPlay(JNIEnv*, jclass, jboolean on) {
    ntr::pad::pad_play.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetPadMap(JNIEnv* env, jclass, jstring map) {
    const char* text = env->GetStringUTFChars(map, nullptr);
    {
        std::lock_guard<std::mutex> lock(ntr::pad::pad_map_mutex);
        ntr::pad::pad_map_text = text ? text : "";
    }
    if (text) env->ReleaseStringUTFChars(map, text);
    ntr::pad::pad_map_new = true;
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetFps(JNIEnv*, jclass, jboolean on) {
    ntr::pad::fps.store(on != JNI_FALSE);
}

extern "C" JNIEXPORT jfloat JNICALL Java_com_strecomp_st_StInput_nativeGameFps(JNIEnv*, jclass) {
    return jfloat(ntr::pad::game_fps10.load()) / 10.0f;
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSaveState(JNIEnv*, jclass, jint slot) {
    ntr::pad::state_save.store(int(slot));
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeLoadState(JNIEnv*, jclass, jint slot) {
    ntr::pad::state_load.store(int(slot));
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetVideo(JNIEnv*, jclass, jboolean gpu, jint scale) {
    ntr::pad::video.store((gpu != JNI_FALSE ? 1 << 8 : 0) | (int(scale) & 0xFF));
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_strecomp_st_StInput_nativeGpuFailed(JNIEnv*, jclass) {
    return ntr::pad::gpu_failed.load() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetCompute(JNIEnv*, jclass, jboolean on) {
    ntr::pad::compute.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_strecomp_st_StInput_nativeComputeFailed(JNIEnv*, jclass) {
    return ntr::pad::compute_failed.load() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetFpsCorner(JNIEnv*, jclass, jint corner) {
    ntr::pad::fps_corner.store(int(corner) & 3);
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetUnpaced(JNIEnv*, jclass, jboolean on) {
    ntr::pad::unpaced.store(on != JNI_FALSE);
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetStretch(JNIEnv*, jclass, jboolean on) {
    ntr::pad::stretch.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetStick(JNIEnv*, jclass, jfloat x, jfloat y) {
    ntr::pad::stick_x.store(int(x * 1000.0f));
    ntr::pad::stick_y.store(int(y * 1000.0f));
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetTextures(JNIEnv*, jclass, jint mode) {
    ntr::pad::textures.store(int(mode));
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetInterpolate(JNIEnv*, jclass, jboolean on) {
    ntr::pad::interpolate.store(on ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetWide(JNIEnv*, jclass, jint mode) {
    ntr::pad::wide_mode.store(std::clamp(int(mode), 0, 3));
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeSetStickMode(JNIEnv*, jclass, jboolean on) {
    ntr::pad::stick_mode.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_strecomp_st_StInput_nativeRequestResume(JNIEnv*, jclass) {
    ntr::pad::resume_done.store(false);
    ntr::pad::resume_request.store(true);
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_strecomp_st_StInput_nativeResumeDone(JNIEnv*, jclass) {
    return ntr::pad::resume_done.load() && !ntr::pad::resume_request.load() ? JNI_TRUE : JNI_FALSE;
}

#endif
