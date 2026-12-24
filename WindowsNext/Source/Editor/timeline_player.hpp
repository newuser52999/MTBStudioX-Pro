#pragma once
// Movie Studio playback, built from the same Core pieces as the native app:
// the project's MediaTimelinePlayback clock, app::TimelineAudio (clip sync,
// WAV streaming, FLAC/Ogg decode) and the AudioMixer, sent to the default
// Windows output through AudioService + WindowsWasapiBackend. Without an
// output device the clock and subtitles still run, silently.
#include "editor_document.hpp"
#include "../AppShell/timeline_audio.hpp"
#include "../Core/audio_service.hpp"
#ifdef _WIN32
#include "../Core/windows_wasapi_backend.hpp"
#endif
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <memory>

namespace mtb::editor {
class TimelinePlayer : public QObject {
 Q_OBJECT
public:
 explicit TimelinePlayer(EditorDocument* doc,QObject* parent=nullptr);
 ~TimelinePlayer()override;
 bool play(double from_s);
 void pause();
 void stop();
 bool playing()const;
 double position_s()const;
 bool output_running()const{return service_.status()==audio::AudioStatus::Running;}
 QString output_name()const{return output_;}
 std::size_t streams()const{return audio_?audio_->stream_count():0;}
 bool audio_ok()const{return audio_ok_;}
 // One playback tick (also used by the self-test).
 bool pump();
 // Self-test without an output device: mix one block and return its peak.
 float offline_peak(int frames);
Q_SIGNALS:
 void position_changed(double seconds);
 void finished();
 void status(const QString& text);
private:
 bool ensure_output();
 void flush_output();
 void output_lost();
 bool load(std::uint64_t id,audio::DecodedWav& decoded)const;
 EditorDocument* doc_;
 // Destruction order matters: TimelineAudio before the mixer, the service
 // before its backend.
 audio::AudioMixer mixer_;
#ifdef _WIN32
 audio::WindowsWasapiBackend backend_;
#endif
 audio::AudioService service_;
 std::unique_ptr<app::TimelineAudio> audio_;
 QTimer timer_;
 QElapsedTimer clock_;
 qint64 last_ms_=0,last_progress_ms_=0;
 std::uint64_t played_ms_=0;
 QString output_;
 bool output_tried_=false,audio_ok_=true;
};
}
