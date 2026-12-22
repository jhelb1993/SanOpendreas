    // CAEScriptAudioEntity: dialogue, four SCM slots and two script events.
    aesound::Sound* voices[7]{};
    bool scriptAudioAvailable() override { return audio::enabled() && aebank::available(); }
    int speechModel(int h) override { return charModel(h); }
    bool sampleReady(int bank,int id) override { return aebank::missionSample(bank,id)>=0; }
    struct HeldBank { int handles[11],count; } held[4]{};
    bool retainMissionSample(int slot,int bank,int id) override {
        int h=aebank::missionSample(bank,id);
        if (h<0) return false;
        auto& r=held[slot-1];
        if (r.count>=11) return false;
        aebank::addRef(h);
        r.handles[r.count++]=h;
        return true;
    }
    bool retainMissionBank(int slot,int bank) override {
        auto& r=held[slot-1];
        int n=aebank::numSounds(bank);
        if (n<=0 || n>11) return false;
        for (int i=r.count;i<n;i++) aebank::missionSample(bank,i);
        while (r.count<n) if (!retainMissionSample(slot,bank,r.count)) return false;
        return true;
    }
    void releaseMissionBank(int slot) override {
        auto& r=held[slot-1];
        while (r.count) aebank::release(r.handles[--r.count]);
    }
    void releaseMissionSample(int slot) override { releaseMissionBank(slot); }
    bool voicePlaying(int slot) override {
        const auto* s=voices[slot];
        return s && s->active && s->p.client==&voices[slot];
    }
    void stopVoice(int slot) override {
        if (voicePlaying(slot)) voices[slot]->stop();
        voices[slot]=nullptr;
    }
    bool playVoice(int slot,int bank,int id,const float* pos) override {
        stopVoice(slot);
        aesound::Params p{};
        p.bank=bank;
        p.id=id;
        p.owner=aesound::OWNER_SPEECH;
        p.client=&voices[slot];
        if (pos) { p.x=pos[0]; p.y=pos[1]; p.z=pos[2]; }
        else p.flags=aesound::SOUND_FRONT_END;
        if (bank==700 && slot>=5 && pc_scm::rules().playerMood)
            p.speed=(pc_scm::rules().playerMood&1) ? 1.04f : .96f;
        auto* s=voices[slot]=aesound::play(p);
        if (s && slot<5) s->loop=false;
        return s!=nullptr;
    }
    void positionVoice(int slot,const float* pos) override {
        if (!voicePlaying(slot)) return;
        voices[slot]->p.flags&=~aesound::SOUND_FRONT_END;
        voices[slot]->setPosition(pos[0],pos[1],pos[2]);
    }
    void configureEvent(int slot,int event) override {
        if (!voicePlaying(slot)) return;
        if (event) voices[slot]->setSpeed(scm::ScriptEvent::speed(event));
        if (!scm::ScriptEvent::loop(event)) voices[slot]->loop=false;
    }
    int conversationAnswer() override {
        return padState(0,10) ? 1 : padState(0,11) ? 2 : 0;
    }
    void missionAmbience(int track) override { pc_audio::missionAmbience(track); }
    void playMissionPassedTune(int id) override { pc_audio::missionPassed(id); }
    void preloadBeat(int id) override { pc_audio::preloadBeat(id); }
    void playBeat() override { pc_audio::playBeat(); }
    void stopBeat() override { pc_audio::stopBeat(); }
    void pauseBeat(bool paused) override { pc_audio::pauseBeat(paused); }
    int beatStatus() override { return pc_audio::beatStatus(); }
    void beatProximity(int offset,int& time,int& type,int& index) override {
        pc_audio::beatProximity(offset,time,type,index);
    }
