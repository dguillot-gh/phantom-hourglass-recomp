// Android only: the on-screen pad's calls into the game (com.phrecomp.ph.PhInput). (The program's output goes to
// logcat and log.txt: log_file.cpp.)
#ifdef __ANDROID__
#include <android/log.h>
#include <jni.h>

#include <algorithm>

#include "achievements.hpp"
#include "pad_input.hpp"

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetButtons(JNIEnv*, jclass, jint held) {
    const uint32_t was = ntr::pad::held.exchange(uint32_t(held));
    ntr::pad::pressed.fetch_or(uint32_t(held) & ~was);  // (a press, kept even if let go before the next frame)
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetMic(JNIEnv*, jclass, jboolean on) {
    ntr::pad::blow.store(on != JNI_FALSE);
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetMicSample(JNIEnv*, jclass, jboolean on) {
    ntr::pad::blow_sample.store(on != JNI_FALSE);
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetLid(JNIEnv*, jclass, jboolean closed) {
    ntr::pad::lid.store(closed != JNI_FALSE);
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeShowScreen(JNIEnv*, jclass, jint layout) {
    ntr::pad::show.store(int(layout));
}

extern "C" JNIEXPORT jint JNICALL Java_com_phrecomp_ph_PhInput_nativeMapOffset(JNIEnv*, jclass) {
    return jint(ntr::pad::map_dy.load());
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_phrecomp_ph_PhInput_nativeMapHidden(JNIEnv*, jclass) {
    return ntr::pad::map_hidden.load() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetMap(JNIEnv*, jclass, jint x, jint y, jint w, jint h) {
    ntr::pad::map_x.store(int(x));
    ntr::pad::map_y.store(int(y));
    ntr::pad::map_h.store(int(h));
    ntr::pad::map_w.store(int(w));
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetSmooth(JNIEnv*, jclass, jboolean on) {
    ntr::pad::smooth.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetHdText(JNIEnv*, jclass, jboolean on) {
    ntr::pad::hd_text.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetSubtitles(JNIEnv*, jclass, jboolean on) {
    ntr::pad::subtitles.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetPadMode(JNIEnv*, jclass, jint mode) {
    ntr::pad::pad_mode.store(mode >= 0 && mode <= 2 ? mode : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetPadPlay(JNIEnv*, jclass, jboolean on) {
    ntr::pad::pad_play.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetPadMap(JNIEnv* env, jclass, jstring map) {
    const char* text = env->GetStringUTFChars(map, nullptr);
    {
        std::lock_guard<std::mutex> lock(ntr::pad::pad_map_mutex);
        ntr::pad::pad_map_text = text ? text : "";
    }
    if (text) env->ReleaseStringUTFChars(map, text);
    ntr::pad::pad_map_new = true;
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetFps(JNIEnv*, jclass, jboolean on) {
    ntr::pad::fps.store(on != JNI_FALSE);
}

extern "C" JNIEXPORT jfloat JNICALL Java_com_phrecomp_ph_PhInput_nativeGameFps(JNIEnv*, jclass) {
    return jfloat(ntr::pad::game_fps10.load()) / 10.0f;
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSaveState(JNIEnv*, jclass, jint slot) {
    ntr::pad::state_save.store(int(slot));
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeLoadState(JNIEnv*, jclass, jint slot) {
    ntr::pad::state_load.store(int(slot));
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetVideo(JNIEnv*, jclass, jboolean gpu, jint scale) {
    ntr::pad::video.store((gpu != JNI_FALSE ? 1 << 8 : 0) | (int(scale) & 0xFF));
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_phrecomp_ph_PhInput_nativeGpuFailed(JNIEnv*, jclass) {
    return ntr::pad::gpu_failed.load() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetFpsCorner(JNIEnv*, jclass, jint corner) {
    ntr::pad::fps_corner.store(int(corner) & 3);
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetUnpaced(JNIEnv*, jclass, jboolean on) {
    ntr::pad::unpaced.store(on != JNI_FALSE);
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetStretch(JNIEnv*, jclass, jboolean on) {
    ntr::pad::stretch.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetStick(JNIEnv*, jclass, jfloat x, jfloat y) {
    ntr::pad::stick_x.store(int(x * 1000.0f));
    ntr::pad::stick_y.store(int(y * 1000.0f));
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetCompute(JNIEnv*, jclass, jboolean on) {
    ntr::pad::compute.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_phrecomp_ph_PhInput_nativeComputeFailed(JNIEnv*, jclass) {
    return ntr::pad::compute_failed.load() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetTextures(JNIEnv*, jclass, jint mode) {
    ntr::pad::textures.store(int(mode));
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetInterpolate(JNIEnv*, jclass, jboolean on) {
    ntr::pad::interpolate.store(on ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetWide(JNIEnv*, jclass, jint mode) {
    ntr::pad::wide_mode.store(std::clamp(int(mode), 0, 2));
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeSetStickMode(JNIEnv*, jclass, jboolean on) {
    ntr::pad::stick_mode.store(on != JNI_FALSE ? 1 : 0);
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeRequestResume(JNIEnv*, jclass) {
    ntr::pad::resume_done.store(false);
    ntr::pad::resume_request.store(true);
}

extern "C" JNIEXPORT jboolean JNICALL Java_com_phrecomp_ph_PhInput_nativeResumeDone(JNIEnv*, jclass) {
    return ntr::pad::resume_done.load() && !ntr::pad::resume_request.load() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jstring JNICALL Java_com_phrecomp_ph_PhInput_nativeAchievementsData(JNIEnv* env, jclass) {
    std::string out;
    if (ph::Achievements* ach = ph::live_achievements.load()) {
        const ph::AchievementsSnapshot snap = ach->snapshot();
        out.reserve(snap.items.size() * 120);
        out += std::to_string(snap.unlocked_count) + "\t" + std::to_string(snap.total_count) + "\t" +
               std::to_string(snap.unlocked_points) + "\t" + std::to_string(snap.total_points) + "\n";
        for (const auto& a : snap.items) {
            out += std::to_string(a.number) + "\t" + a.id + "\t" + a.title + "\t" + a.description + "\t" +
                   std::to_string(a.points) + "\t" + ph::Achievements::category_name(a.category) + "\t" +
                   (a.unlocked ? "1" : "0") + "\t" + std::to_string(a.progress_cur) + "\t" +
                   std::to_string(a.progress_max) + "\n";
        }
    }
    return env->NewStringUTF(out.c_str());
}

extern "C" JNIEXPORT void JNICALL Java_com_phrecomp_ph_PhInput_nativeResetAchievements(JNIEnv*, jclass) {
    if (ph::Achievements* ach = ph::live_achievements.load()) ach->reset_all();
}

#endif
