import AVFoundation

// 音频管理：按 Runtime 的 audio 状态增量同步 BGM（循环）/语音/音效（一次性）。
// iOS 不原生支持 Vorbis：OGG 由引擎 stb_vorbis 解码为 WAV（按源路径缓存）后交给 AVAudioPlayer。
// "*" 表示停止（脚本 .playBGM * / .playVoice *）。
final class EfAudio {
    static let shared = EfAudio()

    var assetRoot = ""
    private var bgmPlayer: AVAudioPlayer?
    private var voicePlayer: AVAudioPlayer?
    private var sePlayer: AVAudioPlayer?
    private var currentBGM: String?
    private var currentVoice: String?
    private var currentSE: String?
    private var sessionReady = false

    /// 每次 advance 后调用：按引擎音频状态增量起停
    func syncState() {
        if !sessionReady {
            try? AVAudioSession.sharedInstance().setCategory(.playback, options: [.mixWithOthers])
            try? AVAudioSession.sharedInstance().setActive(true)
            sessionReady = true
        }
        syncBGM()
        syncVoice()
        syncSE()
    }

    /// 设置面板改音量后应用（播放器实时生效）
    func applyVolumes() {
        bgmPlayer?.volume = EfFFI.shared.bgmVolume
        sePlayer?.volume = EfFFI.shared.seVolume
        voicePlayer?.volume = EfFFI.shared.voiceVolume
    }

    private func playURL(_ name: String, subdir: String) -> URL? {
        guard !name.isEmpty, name != "*", !assetRoot.isEmpty else { return nil }
        let src = assetRoot + "/" + subdir + "/" + name
        guard FileManager.default.fileExists(atPath: src) else { return nil }
        return EfFFI.shared.decodeOGGToCachedWAV(sourcePath: src)
    }

    private func syncBGM() {
        let bgm = EfFFI.shared.bgmFile          // nil=无；"*"=停
        guard bgm != currentBGM else { return }
        currentBGM = bgm
        bgmPlayer?.stop(); bgmPlayer = nil
        guard let url = playURL(bgm ?? "", subdir: "bgm") else { return }
        bgmPlayer = try? AVAudioPlayer(contentsOf: url)
        bgmPlayer?.numberOfLoops = -1
        bgmPlayer?.volume = EfFFI.shared.bgmVolume
        bgmPlayer?.play()
    }

    private func syncVoice() {
        let voice = EfFFI.shared.voiceFile      // 新语音打断上一条
        guard voice != currentVoice else { return }
        currentVoice = voice
        voicePlayer?.stop(); voicePlayer = nil
        guard let url = playURL(voice ?? "", subdir: "voice") else { return }
        voicePlayer = try? AVAudioPlayer(contentsOf: url)
        voicePlayer?.volume = EfFFI.shared.voiceVolume
        voicePlayer?.play()
    }

    private func syncSE() {
        let se = EfFFI.shared.seFile
        guard se != currentSE else { return }
        currentSE = se
        guard let url = playURL(se ?? "", subdir: "se") else { return }
        sePlayer = try? AVAudioPlayer(contentsOf: url)
        sePlayer?.volume = EfFFI.shared.seVolume
        sePlayer?.play()
    }
}
