// Game sounds: finds a template's sound script (loadSoundScript), loads its .wav files once, plays them on a Mixer.
// Spec: docs/formats/sound.md
#pragma once
#include <map>
#include <memory>
#include <string>

#include "audio.h"
#include "conscript.h"
#include "vfs.h"

namespace obf {

class Sounds {
public:
    Sounds(const Vfs& vfs, const Con& con, int rate) : mixer(rate), vfs_(vfs), con_(con) {}
    // A FireArms template fired at `pos` by `source` (any id stable per shooter) at time `now` (s). Single shots play
    // patch 0 and the distant patch 2; automatic weapons (a looping patch 5) loop it while their shooter keeps firing.
    void shot(const std::string& tmpl, const float pos[3], int source, float now);
    void reload(const std::string& tmpl, const float pos[3]);  // patch 1
    void effect(const std::string& tmpl, const float pos[3]);  // an EffectBundle's script: every patch, once
    // A soldier sound (script file of SoldierSound.inc, e.g. "soldierrun.ssc") of the soldier template tmpl; voices in tmpl's radio language.
    void soldier(const std::string& script, int patch, const float pos[3], const std::string& tmpl);
    void tick(float now);  // ends automatic fire that stopped (no shot for 0.25 s)
    // Reads every weapon's, effect's and vehicle part's script and .wav files now: loaded on first use, a weapon's
    // first shot took up to 200 ms of one frame. Returns the files loaded.
    size_t preload();
    // Looping part sounds (engines, tracks, turrets, wings): each template's own script, one loop per key; a key
    // missing from the list stops its loop.
    struct Running {
        long long key;
        std::string tmpl;
        float pos[3];
        float control, speed, accel;  // curve sources Default, Speed (m/s), Acceleration (m/s2)
        int patch = -1;  // only that patch of the script (landing gear: 0 down, 1 up); -1 all
        float vel[3] = {};  // m/s, for the Doppler effect
        std::string script{};  // a soldier's SoldierSound.inc script ("soldierfallinghigh.ssc"), tmpl the soldier
        float dive = 0;  // curve source Engine::DiveAngle
    };
    void loops(const std::vector<Running>& running);
    // Script path of a template, or (children) of its first child (addTemplate, depth-first) of the given type; "" if none.
    std::string script(const std::string& tmpl, const std::string& type = "", bool children = true) const;

    Mixer mixer;

private:
    const SoundPatch* patch(const std::string& path);
    std::string language(const std::string& tmpl) const;
    SoundPatch soldier_patch(const std::string& script, int patch, const std::string& tmpl);
    const SoundPatch* weapon_patch(const std::string& tmpl, size_t index);
    std::shared_ptr<const Wav> wav(const std::string& path);  // cached; null if missing or bad
    int play_patch(const SoundPatch& p, const float pos[3], float control, bool once);
    int play(const std::string& path, const float pos[3], float control);

    const Vfs& vfs_;
    const Con& con_;
    std::map<std::string, std::unique_ptr<SoundPatch>> patches_;  // by script path; null: none
    std::map<std::string, std::shared_ptr<const Wav>> wavs_;      // by path; null: missing or bad
    std::map<std::string, std::string> scripts_;                  // template (+ type) -> script
    std::map<std::string, std::vector<SoundPatch>> weapon_;  // by template: its script's patches
    struct Burst {
        int handle;
        float last;
    };
    std::map<int, Burst> bursts_;  // automatic fire by source
    std::map<long long, int> loops_;  // part key -> mixer handle (-1: no script)
    std::minstd_rand rng_{1};
};

}  // namespace obf
