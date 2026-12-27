// Loop Draft - Android glue: Oboe audio output and the JNI bridge to the Kotlin UI.
// The UI thread calls the JNI functions; Oboe's audio thread calls onAudioReady. They only meet inside
// the engine's lock-free queues.
#include <jni.h>

#include <cstdio>
#include <cstring>

#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <android/log.h>
#include <oboe/Oboe.h>

#include <atomic>
#include <ctime>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "loopdraft/content.h"
#include "loopdraft/session.h"
#include "loopdraft/studio.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "LoopDraft", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "LoopDraft", __VA_ARGS__)

namespace {

// Tiny numbers (denormals) make float maths very slow on ARM. This switches the audio thread to treat them as zero.
inline void flushDenormalsToZero() {
#if defined(__aarch64__)
  uint64_t fpcr;
  __asm__ __volatile__("mrs %0, fpcr" : "=r"(fpcr));
  fpcr |= (1ull << 24);
  __asm__ __volatile__("msr fpcr, %0" : : "r"(fpcr));
#endif
}

class Host : public oboe::AudioStreamDataCallback, public oboe::AudioStreamErrorCallback {
 public:
  bool start(const std::string& filesDir) {
    std::lock_guard<std::mutex> g(lock_);
    savePath_ = filesDir + "/autosave.ldp";
    presetSeenPath_ = filesDir + "/preset_warehouse303.seen";
    beforePresetPath_ = filesDir + "/project_before_preset.ldp";
    wantRunning_ = true;
    return stream_ ? true : open();
  }

  void stop() {
    std::lock_guard<std::mutex> g(lock_);
    wantRunning_ = false;
    if (session_) { session_->engine().stop(); session_->save(savePath_.c_str()); }
    if (stream_) { stream_->stop(); stream_->close(); stream_.reset(); }
    tuner_.reset();
  }

  ld::Session* session() { return session_.get(); }
  void saveIfDirty() { if (session_ && session_->dirty()) session_->save(savePath_.c_str()); }

  std::string info() {
    std::lock_guard<std::mutex> g(lock_);
    if (!stream_) return "audio off";
    char buf[240];
    const auto lat = stream_->calculateLatencyMillis();
    const auto xr = stream_->getXRunCount();
    const double bufMs = 1000.0 * stream_->getBufferSizeInFrames() / double(stream_->getSampleRate());
    // load: how much of the time between two callbacks the engine needs. peak: the highest since the last look.
    const int peak = int(loadPeak_.exchange(0.0f, std::memory_order_relaxed) * 100.0f + 0.5f);
    std::snprintf(buf, sizeof(buf), "%s %d Hz, burst %d, buffer %d (%.0f ms)%s, load %d%% peak %d%%, dropouts %d",
                  oboe::convertToText(stream_->getAudioApi()),
                  stream_->getSampleRate(), stream_->getFramesPerBurst(), stream_->getBufferSizeInFrames(), bufMs,
                  lat ? (", out " + std::to_string(int(lat.value() + 0.5)) + " ms").c_str() : "",
                  int(loadAvg_.load(std::memory_order_relaxed) * 100.0f + 0.5f), peak, xr ? xr.value() : -1);
    return buf;
  }

  // 0 fast (2 bursts), 1 balanced (4), 2 safe (8). The buffer still grows by itself when the phone cannot keep up.
  void setAudioMode(int mode) {
    std::lock_guard<std::mutex> g(lock_);
    audioMode_ = mode < 0 ? 0 : (mode > 2 ? 2 : mode);
    applyAudioMode();
  }

  oboe::DataCallbackResult onAudioReady(oboe::AudioStream* s, void* data, int32_t frames) override {
    if (!denormalsOff_) { flushDenormalsToZero(); denormalsOff_ = true; }
    timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
    float* out = static_cast<float*>(data);
    if (session_ && s->getChannelCount() == 2) session_->engine().renderInterleaved(out, frames);
    else std::memset(out, 0, sizeof(float) * size_t(frames) * size_t(s->getChannelCount()));
    timespec t1; clock_gettime(CLOCK_MONOTONIC, &t1);
    const double took = double(t1.tv_sec - t0.tv_sec) + double(t1.tv_nsec - t0.tv_nsec) * 1e-9;
    const float load = float(took * double(s->getSampleRate()) / double(frames > 0 ? frames : 1));
    const float avg = loadAvg_.load(std::memory_order_relaxed);
    loadAvg_.store(avg + 0.02f * (load - avg), std::memory_order_relaxed);
    if (load > loadPeak_.load(std::memory_order_relaxed)) loadPeak_.store(load, std::memory_order_relaxed);
    if (tuner_) tuner_->tune();            // a dropout makes the buffer one burst longer, so it does not repeat
    return oboe::DataCallbackResult::Continue;
  }

  // Called on its own thread when the output device goes away (headphones unplugged, Bluetooth switched, ...).
  void onErrorAfterClose(oboe::AudioStream*, oboe::Result r) override {
    LOGI("stream closed: %s", oboe::convertToText(r));
    std::lock_guard<std::mutex> g(lock_);
    tuner_.reset();
    stream_.reset();
    if (wantRunning_) open();
  }

 private:
  bool open() {
    oboe::AudioStreamBuilder b;
    b.setDirection(oboe::Direction::Output)
        ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
        ->setSharingMode(oboe::SharingMode::Exclusive)
        ->setFormat(oboe::AudioFormat::Float)
        ->setChannelCount(oboe::ChannelCount::Stereo)
        ->setUsage(oboe::Usage::Game)
        ->setContentType(oboe::ContentType::Music)
        ->setFormatConversionAllowed(true)
        ->setChannelConversionAllowed(true)
        ->setDataCallback(this)
        ->setErrorCallback(this);
    if (sampleRate_ > 0) {   // the engine is already built for this rate: let Oboe convert if the new device differs
      b.setSampleRate(sampleRate_)->setSampleRateConversionQuality(oboe::SampleRateConversionQuality::Medium);
    }
    denormalsOff_ = false;
    const oboe::Result r = b.openStream(stream_);
    if (r != oboe::Result::OK || !stream_) { LOGE("cannot open audio: %s", oboe::convertToText(r)); stream_.reset(); return false; }
    tuner_ = std::make_unique<oboe::LatencyTuner>(*stream_);
    applyAudioMode();
    // Tells the phone how long each callback may take, so it keeps a fast enough core awake for the audio thread.
    stream_->setPerformanceHintEnabled(true);
    loadAvg_.store(0.0f); loadPeak_.store(0.0f);
    if (!session_) {
      sampleRate_ = stream_->getSampleRate();
      session_ = std::make_unique<ld::Session>(double(sampleRate_));
      const bool restored = session_->load(savePath_.c_str());
      FILE* seen = std::fopen(presetSeenPath_.c_str(), "rb");
      if (seen) {
        std::fclose(seen);
        if (restored) LOGI("project restored");
        else { session_->loadStartPreset(); LOGI("starting with the Warehouse 303 preset"); }
      } else {
        // First start of a build that has the preset: open with it once. A project from an earlier
        // build is kept as a file, and UNDO brings it back right away.
        if (restored) session_->save(beforePresetPath_.c_str());
        session_->loadStartPreset();
        if (FILE* m = std::fopen(presetSeenPath_.c_str(), "wb")) std::fclose(m);
        LOGI("starting with the Warehouse 303 preset (first start, earlier project kept=%d)", restored ? 1 : 0);
      }
    }
    const oboe::Result s = stream_->requestStart();
    if (s != oboe::Result::OK) { LOGE("cannot start audio: %s", oboe::convertToText(s)); stream_->close(); stream_.reset(); tuner_.reset(); return false; }
    return true;
  }

  void applyAudioMode() {                  // lock_ is held
    if (!stream_ || !tuner_) return;
    static const int bursts[3] = {2, 4, 8};
    int32_t want = stream_->getFramesPerBurst() * bursts[audioMode_];
    const int32_t cap = stream_->getBufferCapacityInFrames();
    if (cap > 0 && want > cap) want = cap;
    tuner_->setMinimumBufferSize(want);
    tuner_->requestReset();                // the audio thread sets the size at its next callback
    stream_->setBufferSizeInFrames(want);
  }

  std::string presetSeenPath_, beforePresetPath_;
  std::mutex lock_;                       // guards opening and closing the stream, never taken on the audio thread
  std::shared_ptr<oboe::AudioStream> stream_;
  std::unique_ptr<ld::Session> session_;
  std::string savePath_;
  int32_t sampleRate_ = 0;
  bool wantRunning_ = false;
  bool denormalsOff_ = false;
  std::unique_ptr<oboe::LatencyTuner> tuner_;   // made before the stream starts, freed after it is closed
  int audioMode_ = 1;
  std::atomic<float> loadAvg_{0.0f}, loadPeak_{0.0f};
};

Host g_host;
inline ld::Session* S() { return g_host.session(); }
inline bool sceneOk(int s) { return s >= 0 && s < ld::kNumScenes; }

}  // namespace

#define JNI(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_loopdraft_app_Native_##name

// ---- lifecycle ----
JNI(jboolean, start)(JNIEnv* env, jobject, jstring dir) {
  const char* c = env->GetStringUTFChars(dir, nullptr);
  const std::string d = c ? c : "";
  if (c) env->ReleaseStringUTFChars(dir, c);
  return g_host.start(d) ? JNI_TRUE : JNI_FALSE;
}
JNI(void, stop)(JNIEnv*, jobject) { g_host.stop(); }
// The recordings of the real instruments and drums lie in the app's assets (assets/studio). Call it before start().
JNI(void, setAssets)(JNIEnv* env, jobject, jobject assets) {
  static bool done = false;
  if (done || !assets) return;
  done = true;
  AAssetManager* mgr = AAssetManager_fromJava(env, env->NewGlobalRef(assets));   // kept for as long as the app lives
  ld::setStudioReader([mgr](const std::string& file, std::vector<uint8_t>& bytes) {
    timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
    AAsset* a = AAssetManager_open(mgr, ("studio/" + file).c_str(), AASSET_MODE_BUFFER);
    if (!a) { LOGE("no sound pack %s", file.c_str()); return false; }
    const off64_t n = AAsset_getLength64(a);
    const void* p = AAsset_getBuffer(a);
    if (p && n > 0) bytes.assign(static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n);
    AAsset_close(a);
    timespec t1; clock_gettime(CLOCK_MONOTONIC, &t1);
    LOGI("sound pack %s, %d kB, read in %d ms", file.c_str(), int(n / 1024), int(double(t1.tv_sec - t0.tv_sec) * 1e3 + double(t1.tv_nsec - t0.tv_nsec) * 1e-6));
    return !bytes.empty();
  });
}
// The phone is short of memory: recordings nothing plays right now go. They are read again when they are needed.
JNI(void, forgetSounds)(JNIEnv*, jobject) { ld::studioForget(); }
// The real instruments or drums the app knows: "id|name|group|lane|pad" per entry.
JNI(jobjectArray, studioList)(JNIEnv* env, jobject, jboolean drums) {
  const ld::StudioList l = drums == JNI_TRUE ? ld::studioHits() : ld::studioInstruments();
  jobjectArray arr = env->NewObjectArray(l.count, env->FindClass("java/lang/String"), nullptr);
  if (!arr) return nullptr;
  for (int i = 0; i < l.count; ++i) {
    const std::string s = std::to_string(l.first[i].id) + "|" + l.first[i].name + "|" + l.first[i].group + "|" + l.first[i].lane + "|" + l.first[i].pad;
    jstring js = env->NewStringUTF(s.c_str());
    env->SetObjectArrayElement(arr, i, js);
    env->DeleteLocalRef(js);
  }
  return arr;
}
JNI(void, setStudioInstrument)(JNIEnv*, jobject, jint synth, jint id) { if (S()) S()->setStudioInstrument(synth, id); }
JNI(void, setPadSound)(JNIEnv*, jobject, jint pad, jint hit, jboolean audition) { if (S()) S()->setPadSound(pad, hit, audition == JNI_TRUE); }
JNI(void, audition)(JNIEnv*, jobject, jint synth) { if (S()) S()->audition(synth); }
JNI(void, auditionPad)(JNIEnv*, jobject, jint pad) { if (S()) S()->auditionPad(pad); }
JNI(jint, studioCheck)(JNIEnv*, jobject) {
  timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
  int bad = 0, n = 0;
  for (const auto& i : ld::studioInstruments()) { ++n; if (!ld::studioLoad(i.id)) { ++bad; LOGE("cannot play %s", i.name); } }
  for (const auto& i : ld::studioHits()) { ++n; if (!ld::studioPadLoad(i.id, 48000.0)) { ++bad; LOGE("cannot play %s", i.name); } }
  timespec t1; clock_gettime(CLOCK_MONOTONIC, &t1);
  LOGI("studio all=%d bad=%d in %d ms", n, bad, int(double(t1.tv_sec - t0.tv_sec) * 1e3 + double(t1.tv_nsec - t0.tv_nsec) * 1e-6));
  return bad;
}
JNI(jboolean, loadingSounds)(JNIEnv*, jobject) { return S() && S()->loadingSounds() ? JNI_TRUE : JNI_FALSE; }
JNI(void, chooseKit)(JNIEnv*, jobject, jint engine) { if (S()) S()->chooseKit(engine); }
JNI(jint, ownPads)(JNIEnv*, jobject) { return S() ? ld::ownPads(S()->project()) : 0; }
JNI(jstring, info)(JNIEnv* env, jobject) { return env->NewStringUTF(g_host.info().c_str()); }
JNI(void, setAudioMode)(JNIEnv*, jobject, jint mode) { g_host.setAudioMode(mode); }
JNI(void, saveIfDirty)(JNIEnv*, jobject) { g_host.saveIfDirty(); }
JNI(jboolean, poll)(JNIEnv*, jobject) { return S() && S()->poll() ? JNI_TRUE : JNI_FALSE; }

// ---- transport and live play ----
JNI(void, play)(JNIEnv*, jobject, jint scene) { if (S()) S()->engine().play(scene); }
JNI(void, stopTransport)(JNIEnv*, jobject) { if (S()) S()->engine().stop(); }
JNI(void, queueScene)(JNIEnv*, jobject, jint scene) { if (S()) S()->engine().queueScene(scene); }
JNI(void, setSongMode)(JNIEnv*, jobject, jboolean on) { if (S()) S()->engine().setSongMode(on == JNI_TRUE); }
JNI(void, setLoopBar)(JNIEnv*, jobject, jint bar) { if (S()) S()->engine().setLoopBar(bar); }
JNI(void, setRecording)(JNIEnv*, jobject, jboolean on) { if (S()) S()->engine().setRecording(on == JNI_TRUE); }
JNI(void, triggerPad)(JNIEnv*, jobject, jint pad, jint vel) { if (S()) S()->engine().triggerPad(pad, vel); }
JNI(void, noteOn)(JNIEnv*, jobject, jint synth, jint degree, jint vel) { if (S()) S()->engine().noteOn(synth, degree, vel); }
JNI(void, noteOff)(JNIEnv*, jobject, jint synth, jint degree) { if (S()) S()->engine().noteOff(synth, degree); }

// ---- status ----
JNI(jboolean, isPlaying)(JNIEnv*, jobject) { return S() && S()->engine().isPlaying() ? JNI_TRUE : JNI_FALSE; }
JNI(jint, currentStep)(JNIEnv*, jobject) { return S() ? S()->engine().currentStep() : -1; }
JNI(jint, currentScene)(JNIEnv*, jobject) { return S() ? S()->engine().currentScene() : 0; }
JNI(jint, queuedScene)(JNIEnv*, jobject) { return S() ? S()->engine().queuedScene() : -1; }
JNI(jint, chainPos)(JNIEnv*, jobject) { return S() ? S()->engine().chainPos() : 0; }
JNI(jfloat, peak)(JNIEnv*, jobject, jint ch) { return S() ? S()->engine().peak(ch) : 0.0f; }

// ---- undo ----
JNI(void, beginEdit)(JNIEnv*, jobject) { if (S()) S()->beginEdit(); }
JNI(jboolean, undo)(JNIEnv*, jobject) { return S() && S()->undo() ? JNI_TRUE : JNI_FALSE; }
JNI(jboolean, redo)(JNIEnv*, jobject) { return S() && S()->redo() ? JNI_TRUE : JNI_FALSE; }
JNI(jboolean, canUndo)(JNIEnv*, jobject) { return S() && S()->canUndo() ? JNI_TRUE : JNI_FALSE; }
JNI(jboolean, canRedo)(JNIEnv*, jobject) { return S() && S()->canRedo() ? JNI_TRUE : JNI_FALSE; }

// ---- parameters ----
JNI(jfloat, getParam)(JNIEnv*, jobject, jint id, jint index) { return S() ? S()->getParam(id, index) : 0.0f; }
JNI(void, setParam)(JNIEnv*, jobject, jint id, jint index, jfloat v) { if (S()) S()->setParam(id, index, v); }

// ---- patterns ----
JNI(jint, toggleStep)(JNIEnv*, jobject, jint scene, jint pad, jint step, jboolean accent) {
  return S() ? S()->toggleDrumStep(scene, pad, step, accent == JNI_TRUE) : 0;
}
// 8 rows of kMaxSteps (256) steps, row after row.
JNI(jbyteArray, drumGrid)(JNIEnv* env, jobject, jint scene) {
  const jsize n = ld::kNumPads * ld::kMaxSteps;
  jbyteArray arr = env->NewByteArray(n);
  if (arr && S() && sceneOk(scene))
    env->SetByteArrayRegion(arr, 0, n, reinterpret_cast<const jbyte*>(S()->project().scenes[scene].drums.steps));
  return arr;
}
JNI(jboolean, toggleNote)(JNIEnv*, jobject, jint scene, jint synth, jint step, jint degree, jboolean accent, jboolean slide) {
  return S() && S()->toggleNote(scene, synth, step, degree, accent == JNI_TRUE, 1, slide == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}
// Flat list: step, degree, length, velocity, flags (1 = slide) for every note.
JNI(jintArray, notes)(JNIEnv* env, jobject, jint scene, jint synth) {
  if (!S() || !sceneOk(scene) || synth < 0 || synth >= ld::kNumSynths) return env->NewIntArray(0);
  const ld::SynthPattern& p = S()->project().scenes[scene].synth[synth];
  const jsize n = p.count * 5;
  jintArray arr = env->NewIntArray(n);
  if (!arr || n == 0) return arr;
  jint* d = env->GetIntArrayElements(arr, nullptr);
  if (!d) return arr;
  for (int i = 0; i < p.count; ++i) {
    d[i * 5] = p.notes[i].step; d[i * 5 + 1] = p.notes[i].degree; d[i * 5 + 2] = p.notes[i].len; d[i * 5 + 3] = p.notes[i].vel;
    d[i * 5 + 4] = p.notes[i].flags;
  }
  env->ReleaseIntArrayElements(arr, d, 0);
  return arr;
}
JNI(jint, degreeMidi)(JNIEnv*, jobject, jint synth, jint degree) {
  if (!S() || synth < 0 || synth >= ld::kNumSynths) return 60;
  return ld::degreeToMidi(S()->project(), S()->project().synths[synth].octaveShift, degree);
}

// ---- scenes and song ----
JNI(jint, sceneBars)(JNIEnv*, jobject, jint scene) { return S() && sceneOk(scene) ? S()->project().scenes[scene].bars : 1; }
JNI(void, setSceneBars)(JNIEnv*, jobject, jint scene, jint bars) { if (S()) S()->setSceneBars(scene, bars); }
JNI(void, copyScene)(JNIEnv*, jobject, jint from, jint to) { if (S()) S()->copyScene(from, to); }
JNI(void, clearScene)(JNIEnv*, jobject, jint scene) { if (S()) S()->clearScene(scene); }
JNI(jintArray, chain)(JNIEnv* env, jobject) {
  if (!S()) return env->NewIntArray(0);
  const ld::Project& p = S()->project();
  jintArray arr = env->NewIntArray(p.chainLen);
  if (arr) env->SetIntArrayRegion(arr, 0, p.chainLen, reinterpret_cast<const jint*>(p.chain));
  return arr;
}
JNI(void, chainAdd)(JNIEnv*, jobject, jint scene) { if (S()) S()->chainAdd(scene); }
JNI(void, chainRemove)(JNIEnv*, jobject, jint pos) { if (S()) S()->chainRemove(pos); }
JNI(jfloat, defaultParam)(JNIEnv*, jobject, jint id, jint index) { return ld::Session::defaultParam(id, index); }
JNI(void, resetToDemo)(JNIEnv*, jobject) { if (S()) S()->resetToDemo(); }
JNI(void, loadStartPreset)(JNIEnv*, jobject) { if (S()) S()->loadStartPreset(); }

JNI(void, setDrumStep)(JNIEnv*, jobject, jint scene, jint pad, jint step, jint value) {
  if (S()) S()->setDrumStep(scene, pad, step, value);
}
JNI(void, loadJungleKit)(JNIEnv*, jobject) { if (S()) S()->loadJungleKit(); }
JNI(void, loadStandardKit)(JNIEnv*, jobject) { if (S()) S()->loadStandardKit(); }
JNI(void, setChainAuto)(JNIEnv*, jobject, jint pos, jint track, jint lane, jint paramId, jfloat startVal, jfloat endVal) {
  if (S()) S()->setChainAuto(pos, track, lane, paramId, startVal, endVal);
}
JNI(void, setChainAutoLive)(JNIEnv*, jobject, jint pos, jint track, jint lane, jint paramId, jfloat startVal, jfloat endVal) {
  if (S()) S()->setChainAuto(pos, track, lane, paramId, startVal, endVal, false);
}
// Named projects: plain files the app keeps in its own folder.
JNI(jboolean, saveProjectCopy)(JNIEnv* env, jobject, jstring path) {
  if (!S() || !path) return JNI_FALSE;
  const char* c = env->GetStringUTFChars(path, nullptr);
  const bool ok = c && S()->saveCopy(c);
  if (c) env->ReleaseStringUTFChars(path, c);
  return ok ? JNI_TRUE : JNI_FALSE;
}
JNI(jboolean, openProject)(JNIEnv* env, jobject, jstring path) {
  if (!S() || !path) return JNI_FALSE;
  const char* c = env->GetStringUTFChars(path, nullptr);
  const bool ok = c && S()->openProject(c);
  if (c) env->ReleaseStringUTFChars(path, c);
  return ok ? JNI_TRUE : JNI_FALSE;
}
JNI(jfloatArray, chainAuto)(JNIEnv* env, jobject, jint pos, jint track) {
  jfloatArray arr = env->NewFloatArray(9);
  if (!arr || !S()) return arr;
  const ld::Project& p = S()->project();
  float out[9] = {-1, 0, 0, -1, 0, 0, -1, 0, 0};
  if (pos >= 0 && pos < p.chainLen && track >= 0 && track < ld::kNumTracks) {
    for (int ln = 0; ln < ld::kAutoPerTrack; ++ln) {
      const auto& al = p.chainAuto[pos].tracks[track][ln];
      out[ln * 3 + 0] = float(al.paramId);
      out[ln * 3 + 1] = al.startVal;
      out[ln * 3 + 2] = al.endVal;
    }
  }
  env->SetFloatArrayRegion(arr, 0, 9, out);
  return arr;
}
JNI(void, writeBreakPattern)(JNIEnv*, jobject, jint scene) { if (S()) S()->writeBreakPattern(scene); }

// Outline of a pad's sound for the display: n peak values 0..1.
JNI(jfloatArray, padWave)(JNIEnv* env, jobject, jint pad, jint n) {
  if (n < 1) n = 1;
  if (n > 256) n = 256;
  jfloatArray arr = env->NewFloatArray(n);
  if (!arr || !S()) return arr;
  float buf[256] = {};
  S()->padWaveform(pad, buf, n);
  env->SetFloatArrayRegion(arr, 0, n, buf);
  return arr;
}

// ---- export ----
// The UI thread takes a snapshot of the project; a worker thread then renders from that copy,
// so editing can go on while a long song is being rendered.
namespace {
std::mutex g_exportLock;
std::unique_ptr<ld::Project> g_exportProject;
std::shared_ptr<const ld::Sample> g_exportBreak;   // the user's own break, if the project plays one
bool exportCopy(ld::Project& out) {
  std::lock_guard<std::mutex> g(g_exportLock);
  if (!g_exportProject) return false;
  out = *g_exportProject;
  return true;
}
std::string jstr(JNIEnv* env, jstring s) {
  const char* c = env->GetStringUTFChars(s, nullptr);
  const std::string out = c ? c : "";
  if (c) env->ReleaseStringUTFChars(s, c);
  return out;
}
}  // namespace

JNI(void, snapshotForExport)(JNIEnv*, jobject) {
  if (!S()) return;
  std::lock_guard<std::mutex> g(g_exportLock);
  g_exportProject = std::make_unique<ld::Project>(S()->project());
  g_exportBreak = S()->activeBreak();
}
JNI(jboolean, exportMidi)(JNIEnv* env, jobject, jstring path, jboolean song, jint scene) {
  auto p = std::make_unique<ld::Project>();
  if (!exportCopy(*p)) return JNI_FALSE;
  const std::vector<uint8_t> bytes = ld::buildMidi(*p, song == JNI_TRUE, scene);
  FILE* f = std::fopen(jstr(env, path).c_str(), "wb");
  if (!f) return JNI_FALSE;
  const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
  return (std::fclose(f) == 0 && ok) ? JNI_TRUE : JNI_FALSE;
}
// stem: -1 = full mix, 0 = drums, 1 = bass, 2 = lead. Safe to call from a worker thread.
JNI(jboolean, exportWav)(JNIEnv* env, jobject, jstring path, jboolean song, jint scene, jint stem) {
  auto p = std::make_unique<ld::Project>();
  if (!exportCopy(*p)) return JNI_FALSE;
  ld::RenderOptions o;
  o.songMode = song == JNI_TRUE; o.scene = scene; o.soloTrack = stem;
  std::shared_ptr<const ld::Sample> brk;
  { std::lock_guard<std::mutex> g(g_exportLock); brk = g_exportBreak; }
  if (brk) for (int i = 0; i < ld::kNumPads; ++i) o.samples[i] = brk.get();
  const ld::RenderResult r = ld::renderOffline(*p, o);
  return ld::writeWav16(jstr(env, path).c_str(), r.l.data(), r.r.data(), r.l.size(), r.sampleRate) ? JNI_TRUE : JNI_FALSE;
}
JNI(void, setFxSlot)(JNIEnv*, jobject, jint track, jint slot, jint type, jfloat amount, jfloat rate, jboolean bypass) {
  if (S()) S()->setFxSlot(track, slot, type, amount, rate, bypass == JNI_TRUE);
}
JNI(void, setFxSlotLive)(JNIEnv*, jobject, jint track, jint slot, jint type, jfloat amount, jfloat rate, jboolean bypass) {
  if (S()) S()->setFxSlot(track, slot, type, amount, rate, bypass == JNI_TRUE, false);
}
JNI(jfloatArray, fxSlot)(JNIEnv* env, jobject, jint track, jint slot) {
  jfloatArray arr = env->NewFloatArray(4);
  if (!arr || !S()) return arr;
  const ld::Project& p = S()->project();
  float out[4] = {0, 0.5f, 0.4f, 0};
  if (track >= 0 && track < ld::kNumTracks && slot >= 0 && slot < ld::kFxSlots) {
    const auto& fs = p.fx[track].slots[slot];
    out[0] = float(fs.type); out[1] = fs.amount; out[2] = fs.rate; out[3] = fs.bypass ? 1.0f : 0.0f;
  }
  env->SetFloatArrayRegion(arr, 0, 4, out);
  return arr;
}
// ---- the full pedal (four knobs, character, mix, flags) ----
JNI(jfloatArray, fxSlotFull)(JNIEnv* env, jobject, jint track, jint slot) {
  jfloatArray arr = env->NewFloatArray(9);
  if (!arr || !S()) return arr;
  float out[9] = {0, 0.5f, 0.4f, 0, 0, 0.5f, 0.5f, 1.0f, 0};
  if (track >= 0 && track < ld::kNumTracks && slot >= 0 && slot < ld::kFxSlots) {
    const ld::FxSlot& fs = S()->project().fx[track].slots[slot];
    out[0] = float(fs.type); out[1] = fs.amount; out[2] = fs.rate; out[3] = fs.bypass ? 1.0f : 0.0f;
    out[4] = float(fs.voice); out[5] = fs.p3; out[6] = fs.p4; out[7] = fs.mix; out[8] = float(fs.flags);
  }
  env->SetFloatArrayRegion(arr, 0, 9, out);
  return arr;
}
JNI(void, setFxSlotFull)(JNIEnv*, jobject, jint track, jint slot, jint type, jfloat amount, jfloat rate, jboolean bypass,
                         jint voice, jfloat p3, jfloat p4, jfloat mix, jint flags, jboolean undoStep) {
  if (!S()) return;
  ld::FxSlot fs;
  if (type < 0) type = 0;
  if (type >= ld::kNumFxTypes) type = ld::kNumFxTypes - 1;
  fs.type = ld::FxType(type); fs.amount = amount; fs.rate = rate; fs.bypass = bypass == JNI_TRUE;
  fs.voice = uint8_t(voice < 0 ? 0 : voice); fs.p3 = p3; fs.p4 = p4; fs.mix = mix; fs.flags = uint8_t(flags & 3);
  S()->setFxSlotFull(track, slot, fs, undoStep == JNI_TRUE);
}
JNI(void, setFxVoice)(JNIEnv*, jobject, jint track, jint slot, jint voice) { if (S()) S()->setFxVoice(track, slot, voice); }
JNI(void, setFxFlags)(JNIEnv*, jobject, jint track, jint slot, jint flags) { if (S()) S()->setFxFlags(track, slot, flags); }
JNI(jint, fxVoices)(JNIEnv*, jobject, jint type) { return type >= 0 && type < ld::kNumFxTypes ? jint(ld::kFxVoices[type]) : 1; }
JNI(jboolean, fxCanSync)(JNIEnv*, jobject, jint type, jint voice) {
  return type >= 0 && type < ld::kNumFxTypes && ld::fxCanSync(ld::FxType(type), voice) ? JNI_TRUE : JNI_FALSE;
}

// ---- the three LFOs ----
JNI(jfloatArray, lfo)(JNIEnv* env, jobject, jint i) {
  jfloatArray arr = env->NewFloatArray(6);
  if (!arr || !S()) return arr;
  float out[6] = {-1, 0, 0, 1, 0.4f, 0.5f};
  if (i >= 0 && i < ld::kNumLfos) {
    const ld::ModLfo& l = S()->project().lfos[i];
    out[0] = float(l.paramId); out[1] = float(l.index); out[2] = float(l.shape); out[3] = float(l.sync); out[4] = l.rate; out[5] = l.depth;
  }
  env->SetFloatArrayRegion(arr, 0, 6, out);
  return arr;
}
JNI(void, setLfo)(JNIEnv*, jobject, jint i, jint paramId, jint index, jint shape, jboolean sync, jfloat rate, jfloat depth, jboolean undoStep) {
  if (!S()) return;
  ld::ModLfo l;
  l.paramId = int16_t(paramId); l.index = int16_t(index); l.shape = uint8_t(shape < 0 ? 0 : shape);
  l.sync = sync == JNI_TRUE ? 1 : 0; l.rate = rate; l.depth = depth;
  S()->setLfo(i, l, undoStep == JNI_TRUE);
}
JNI(jfloat, lfoValue)(JNIEnv*, jobject, jint i) { return S() && i >= 0 && i < ld::kNumLfos ? S()->engine().lfoValue(i) : 0.0f; }
JNI(jboolean, lfoCanMove)(JNIEnv*, jobject, jint id) { return ld::lfoCanMove(id) ? JNI_TRUE : JNI_FALSE; }
// How long one round of the LFO takes: in beats when it follows the tempo, else in seconds.
JNI(jfloat, lfoLength)(JNIEnv*, jobject, jfloat rate, jboolean sync) {
  return sync == JNI_TRUE ? ld::lfoBeats(rate) : 1.0f / ld::lfoHz(rate);
}

// ---- several changes as one undo step, patterns from MIDI files, the song order ----
JNI(void, beginBatch)(JNIEnv*, jobject) { if (S()) S()->beginBatch(); }
JNI(void, endBatch)(JNIEnv*, jobject) { if (S()) S()->endBatch(); }
JNI(jint, putMidi)(JNIEnv* env, jobject, jint scene, jint part, jbyteArray bytes) {
  if (!S() || !bytes) return 0;
  const jsize n = env->GetArrayLength(bytes);
  if (n <= 0 || n > (1 << 20)) return 0;
  std::vector<uint8_t> buf(static_cast<size_t>(n));
  env->GetByteArrayRegion(bytes, 0, n, reinterpret_cast<jbyte*>(buf.data()));
  return S()->putMidi(scene, part, buf.data(), buf.size());
}
JNI(jboolean, previewMidi)(JNIEnv* env, jobject, jbyteArray bytes, jint part) {
  if (!S() || !bytes) return JNI_FALSE;
  const jsize n = env->GetArrayLength(bytes);
  if (n <= 0 || n > (1 << 20)) return JNI_FALSE;
  std::vector<uint8_t> buf(static_cast<size_t>(n));
  env->GetByteArrayRegion(bytes, 0, n, reinterpret_cast<jbyte*>(buf.data()));
  return S()->previewMidi(buf.data(), buf.size(), part) ? JNI_TRUE : JNI_FALSE;
}
JNI(void, stopPreview)(JNIEnv*, jobject) { if (S()) S()->preview(nullptr); }
JNI(jboolean, previewing)(JNIEnv*, jobject) { return S() && S()->previewing() ? JNI_TRUE : JNI_FALSE; }
JNI(void, setChain)(JNIEnv* env, jobject, jintArray scenes) {
  if (!S() || !scenes) return;
  const jsize n = env->GetArrayLength(scenes);
  if (n < 1 || n > ld::kMaxChain) return;
  std::vector<jint> buf(static_cast<size_t>(n));
  env->GetIntArrayRegion(scenes, 0, n, buf.data());
  std::vector<int> order(buf.begin(), buf.end());
  S()->setChain(order.data(), int(order.size()));
}
JNI(void, growScene)(JNIEnv*, jobject, jint scene, jint bars) { if (S()) S()->growScene(scene, bars); }
// How many notes a synth has in a groove, and how many drum hits: the screen shows what is filled.
JNI(jint, partFill)(JNIEnv*, jobject, jint scene, jint part) {
  if (!S() || !sceneOk(scene)) return 0;
  const ld::Scene& sc = S()->project().scenes[scene];
  if (part >= 1 && part <= ld::kNumSynths) return sc.synth[part - 1].count;
  int n = 0;
  const int steps = sc.bars * ld::kStepsPerBar;
  for (int pad = 0; pad < ld::kNumPads; ++pad) for (int st = 0; st < steps && st < ld::kMaxSteps; ++st) n += sc.drums.steps[pad][st] != 0;
  return n;
}
JNI(void, applyInstrument)(JNIEnv*, jobject, jint synth, jint preset) {
  if (S()) S()->applyInstrument(synth, preset);
}
JNI(void, setActiveSynths)(JNIEnv*, jobject, jint count) {
  if (S()) S()->setActiveSynths(count);
}

JNI(void, setDrumEngine)(JNIEnv*, jobject, jint engine) {
  if (S()) S()->setDrumEngine(engine);
}
JNI(void, applyJungleTuning)(JNIEnv*, jobject, jfloat pitch, jfloat tight, jfloat crunch) {
  if (S()) S()->applyJungleTuning(pitch, tight, crunch);
}
JNI(jboolean, loadJungleBreakWav)(JNIEnv* env, jobject, jstring path) {
  if (!S() || !path) return JNI_FALSE;
  const char* c = env->GetStringUTFChars(path, nullptr);
  const bool ok = c && S()->loadJungleBreakWav(c);
  if (c) env->ReleaseStringUTFChars(path, c);
  return ok ? JNI_TRUE : JNI_FALSE;
}
JNI(jboolean, resampleSceneToJungle)(JNIEnv*, jobject, jint scene) {
  return S() && S()->resampleSceneToJungle(scene) ? JNI_TRUE : JNI_FALSE;
}
JNI(jboolean, hasOwnBreak)(JNIEnv*, jobject) {
  return S() && S()->activeBreak() ? JNI_TRUE : JNI_FALSE;
}

JNI(void, setKitHardness)(JNIEnv*, jobject, jfloat hardness) {
  if (S()) S()->setKitHardness(hardness);
}
JNI(void, synthesizeCustomPad)(JNIEnv*, jobject, jint pad, jboolean audition) {
  if (S()) S()->synthesizeCustomPad(pad, audition == JNI_TRUE);
}
JNI(void, applyDrumSynthTemplate)(JNIEnv*, jobject, jint pad, jint tmpl) {
  if (S()) S()->applyDrumSynthTemplate(pad, tmpl);
}
JNI(void, clearCustomPad)(JNIEnv*, jobject, jint pad) { if (S()) S()->clearCustomPad(pad); }
JNI(jboolean, padIsSynth)(JNIEnv*, jobject, jint pad) {
  return S() && pad >= 0 && pad < ld::kNumPads && S()->project().customDrums[pad].enabled ? JNI_TRUE : JNI_FALSE;
}

// Presets and grooves as JSON text (engine/include/loopdraft/content.h). The result is "" when all went well,
// otherwise the error message for the user.
JNI(jstring, importContent)(JNIEnv* env, jobject, jstring json, jint scene, jint synth, jboolean tempoKey) {
  std::string err = "the audio engine is not running";
  if (S()) {
    ld::ContentTarget tg;
    tg.scene = scene; tg.synth = synth; tg.tempoAndKey = tempoKey == JNI_TRUE;
    if (S()->importContent(jstr(env, json), tg, err)) err.clear();
  }
  return env->NewStringUTF(err.c_str());
}
// One part of a groove file without its sounds: its drums (from 0, to 0) or the notes of one of its synth tracks
// (from 1 .. 4) onto synth track `to`. The result is the length in bars, 0 if the file holds nothing there.
// withSound: it also brings the kit or instrument (and pedals) it was written for; then the notes stay as written.
JNI(jint, putContentPart)(JNIEnv* env, jobject, jstring json, jint scene, jint from, jint to, jboolean withSound) {
  std::string err;
  return S() ? S()->putContentPart(jstr(env, json), scene, from, to, err, withSound == JNI_TRUE) : 0;
}
JNI(jboolean, previewContentPart)(JNIEnv* env, jobject, jstring json, jint from, jint to, jboolean withSound) {
  std::string err;
  return S() && S()->previewContentPart(jstr(env, json), from, to, err, withSound == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}
// Only the sounds of a content file (of a groove: kit, instruments, pedals), not its patterns. "" when all went well.
JNI(jstring, importContentSounds)(JNIEnv* env, jobject, jstring json, jboolean tempoAndKey) {
  std::string err = "the audio engine is not running";
  if (S() && S()->importContentSounds(jstr(env, json), err, tempoAndKey == JNI_TRUE)) err.clear();
  return env->NewStringUTF(err.c_str());
}
// A note of a given length in sixteenths: new, or the one that is there made that long.
JNI(jboolean, putNote)(JNIEnv*, jobject, jint scene, jint synth, jint step, jint degree, jint len, jboolean accent) {
  return S() && S()->putNote(scene, synth, step, degree, len, accent == JNI_TRUE) ? JNI_TRUE : JNI_FALSE;
}
JNI(jstring, checkContent)(JNIEnv* env, jobject, jstring json) {
  std::string err;
  if (ld::checkContent(jstr(env, json), err)) err.clear();
  return env->NewStringUTF(err.c_str());
}
// kind: 0 instrument (of `synth`), 1 drum kit, 2 groove (of `scene`, with its sounds)
JNI(jstring, exportContent)(JNIEnv* env, jobject, jint kind, jint scene, jint synth, jstring name) {
  std::string out;
  if (S()) {
    const std::string nm = jstr(env, name);
    if (kind == 0) out = ld::instrumentToJson(S()->project(), synth, nm);
    else if (kind == 1) out = ld::drumkitToJson(S()->project(), nm);
    else out = ld::grooveToJson(S()->project(), scene, nm);
  }
  return env->NewStringUTF(out.c_str());
}
