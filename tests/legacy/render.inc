// Verbatim Output::fill from Spotify-EQ-Diagnose/src/windows_audio.hpp.
    template<class Next> void fill(unsigned& measured,Next next) {
        UINT32 used=padding();
        measured=used;
        require(!started || used!=0,"Render-Unterlauf");
        UINT32 frames=capacity-used;
        if (!frames) return;
        BYTE* dst=nullptr;
        check(writer->GetBuffer(frames,&dst),"Render-GetBuffer");
        try {
            for (UINT32 i=0;i<frames;++i) {
                Frame f=next();
                for (float v : f.v)
                    require(std::isfinite(v) && std::abs(v)<=1.f,"Schutzgrenze am Renderer");
                std::memcpy(dst+i*sizeof(Frame),&f,sizeof(Frame));
            }
        } catch (...) {
            writer->ReleaseBuffer(frames,AUDCLNT_BUFFERFLAGS_SILENT);
            throw;
        }
        check(writer->ReleaseBuffer(frames,0),"Render-ReleaseBuffer");
    }
