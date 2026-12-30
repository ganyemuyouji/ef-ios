import Foundation

// Swift 端对 C++ Runtime 的薄封装，供 PlayerViewController 调用
final class EfFFI {
    static let shared = EfFFI()

    private var rt: OpaquePointer?

    private init() {
        rt = ef_runtime_create()
    }

    deinit {
        if let rt = rt {
            ef_runtime_destroy(rt)
        }
    }

    func setArchives(_ paths: [String]) {
        guard let rt = rt else { return }
        paths.withUnsafeBufferPointer { ptr in
            // 将 [String] 转成 const char* const* 数组（短生命周期，仅本次调用）
            var cPaths = ptr.map { $0.withCString { strdup($0) } }
            defer { cPaths.forEach { free($0) } }
            let cArray: [UnsafePointer<CChar>?] = cPaths.map { $0.map { UnsafePointer<CChar>($0) } }
            cArray.withUnsafeBufferPointer { buf in
                ef_runtime_set_archives(rt, buf.baseAddress, Int32(cArray.count))
            }
        }
    }

    func startScript(_ name: String) -> Bool {
        guard let rt = rt else { return false }
        return ef_runtime_start_script(rt, name) == 1
    }

    func advance() -> Bool {
        guard let rt = rt else { return false }
        return ef_runtime_advance(rt) == 1
    }

    var dialogueText: String? {
        guard let rt = rt else { return nil }
        guard let p = ef_runtime_dialogue_text(rt) else { return nil }
        return String(cString: p)
    }

    var dialogueSpeaker: String? {
        guard let rt = rt else { return nil }
        guard let p = ef_runtime_dialogue_speaker(rt) else { return nil }
        return String(cString: p)
    }

    var choiceCount: Int {
        guard let rt = rt else { return 0 }
        return Int(ef_runtime_choice_count(rt))
    }

    func choiceText(at index: Int) -> String? {
        guard let rt = rt else { return nil }
        guard let p = ef_runtime_choice_text(rt, Int32(index)) else { return nil }
        return String(cString: p)
    }

    func selectChoice(_ index: Int) {
        guard let rt = rt else { return }
        ef_runtime_select_choice(rt, Int32(index))
    }

    func save(slotId: Int, path: String) -> Bool {
        guard let rt = rt else { return false }
        return ef_runtime_save(rt, Int32(slotId), path) == 1
    }

    func load(slotId: Int, path: String) -> Bool {
        guard let rt = rt else { return false }
        return ef_runtime_load(rt, Int32(slotId), path) == 1
    }

    func setBgmVolume(_ v: Float) {
        guard let rt = rt else { return }
        ef_runtime_set_bgm_volume(rt, v)
    }

    func setSeVolume(_ v: Float) {
        guard let rt = rt else { return }
        ef_runtime_set_se_volume(rt, v)
    }

    func setVoiceVolume(_ v: Float) {
        guard let rt = rt else { return }
        ef_runtime_set_voice_volume(rt, v)
    }

    // MARK: - 画面图层 / 音频状态（外壳渲染用）

    struct EfLayer {
        let name: String
        let texture: String
        let visible: Bool
    }

    /// 当前全部图层（.stage 维护；顺序即脚本声明顺序）
    var layers: [EfLayer] {
        guard let rt = rt else { return [] }
        let count = Int(ef_runtime_layer_count(rt))
        return (0..<count).map { i in
            EfLayer(
                name: cString(ef_runtime_layer_name(rt, Int32(i))),
                texture: cString(ef_runtime_layer_texture(rt, Int32(i))),
                visible: ef_runtime_layer_visible(rt, Int32(i)) == 1
            )
        }
    }

    /// 当前 BGM 文件名（空=无/已停）
    var bgmFile: String? {
        guard let rt = rt else { return nil }
        let s = cString(ef_runtime_bgm(rt))
        return s.isEmpty ? nil : s
    }

    /// 最近一次音效文件名（空=无）
    var seFile: String? {
        guard let rt = rt else { return nil }
        let s = cString(ef_runtime_se(rt))
        return s.isEmpty ? nil : s
    }

    /// 当前语音文件名（空=无）
    var voiceFile: String? {
        guard let rt = rt else { return nil }
        let s = cString(ef_runtime_voice(rt))
        return s.isEmpty ? nil : s
    }

    /// 消费一次 .shakeScreen 抖动请求（读即清）
    func takeShake() -> Bool {
        guard let rt = rt else { return false }
        return ef_runtime_take_shake(rt) == 1
    }

    /// 当前 .movie 视频文件名（空=无/停止）
    var errorMessage: String {
        guard let rt = rt else { return "" }
        return cString(ef_runtime_error(rt))
    }

    var finished: Bool {
        guard let rt = rt else { return false }
        return ef_runtime_finished(rt) == 1
    }

    var movieFile: String? {
        guard let rt = rt else { return nil }
        let s = cString(ef_runtime_movie(rt))
        return s.isEmpty ? nil : s
    }

    // 音量（设置面板用；setter 已有）
    var bgmVolume: Float { rt.map { ef_runtime_get_bgm_volume($0) } ?? 1 }
    var seVolume: Float { rt.map { ef_runtime_get_se_volume($0) } ?? 1 }
    var voiceVolume: Float { rt.map { ef_runtime_get_voice_volume($0) } ?? 1 }

    private func cString(_ p: UnsafePointer<CChar>?) -> String {
        guard let p = p else { return "" }
        return String(cString: p)
    }

    /// 解码 OGG → WAV（结果缓存于 tmp/efaudio，按源路径去重；失败返回 nil）
    func decodeOGGToCachedWAV(sourcePath: String) -> URL? {
        let fm = FileManager.default
        let cacheDir = URL(fileURLWithPath: NSTemporaryDirectory())
            .appendingPathComponent("efaudio", isDirectory: true)
        try? fm.createDirectory(at: cacheDir, withIntermediateDirectories: true)
        let key = sourcePath
            .replacingOccurrences(of: "/", with: "_")
            .replacingOccurrences(of: ":", with: "_")
        let outURL = cacheDir.appendingPathComponent(key + ".wav")
        if fm.fileExists(atPath: outURL.path) { return outURL }
        let ok = sourcePath.withCString { inP in
            outURL.path.withCString { outP in
                ef_audio_decode_ogg_to_wav(inP, outP)
            }
        }
        return ok == 1 ? outURL : nil
    }
}

// 导出 C ABI 符号（实际实现在 C++ Runtime 的桥接实现文件中）
@_silgen_name("ef_runtime_create")
private func ef_runtime_create() -> OpaquePointer?
@_silgen_name("ef_runtime_destroy")
private func ef_runtime_destroy(_ rt: OpaquePointer?)
@_silgen_name("ef_runtime_set_archives")
private func ef_runtime_set_archives(_ rt: OpaquePointer?, _ paths: UnsafePointer<UnsafePointer<CChar>?>?, _ count: Int32)
@_silgen_name("ef_runtime_start_script")
private func ef_runtime_start_script(_ rt: OpaquePointer?, _ name: UnsafePointer<CChar>?) -> Int32
@_silgen_name("ef_runtime_advance")
private func ef_runtime_advance(_ rt: OpaquePointer?) -> Int32
@_silgen_name("ef_runtime_dialogue_text")
private func ef_runtime_dialogue_text(_ rt: OpaquePointer?) -> UnsafePointer<CChar>?
@_silgen_name("ef_runtime_dialogue_speaker")
private func ef_runtime_dialogue_speaker(_ rt: OpaquePointer?) -> UnsafePointer<CChar>?
@_silgen_name("ef_runtime_choice_count")
private func ef_runtime_choice_count(_ rt: OpaquePointer?) -> Int32
@_silgen_name("ef_runtime_choice_text")
private func ef_runtime_choice_text(_ rt: OpaquePointer?, _ index: Int32) -> UnsafePointer<CChar>?
@_silgen_name("ef_runtime_select_choice")
private func ef_runtime_select_choice(_ rt: OpaquePointer?, _ index: Int32)
@_silgen_name("ef_runtime_save")
private func ef_runtime_save(_ rt: OpaquePointer?, _ slot: Int32, _ path: UnsafePointer<CChar>?) -> Int32
@_silgen_name("ef_runtime_load")
private func ef_runtime_load(_ rt: OpaquePointer?, _ slot: Int32, _ path: UnsafePointer<CChar>?) -> Int32
@_silgen_name("ef_runtime_set_bgm_volume")
private func ef_runtime_set_bgm_volume(_ rt: OpaquePointer?, _ v: Float)
@_silgen_name("ef_runtime_set_se_volume")
private func ef_runtime_set_se_volume(_ rt: OpaquePointer?, _ v: Float)
@_silgen_name("ef_runtime_set_voice_volume")
private func ef_runtime_set_voice_volume(_ rt: OpaquePointer?, _ v: Float)

// ---- 画面图层 / 音频状态（.stage 与 .playBGM/.playSE/.playVoice 维护）----
@_silgen_name("ef_runtime_layer_count")
private func ef_runtime_layer_count(_ rt: OpaquePointer?) -> Int32
@_silgen_name("ef_runtime_layer_name")
private func ef_runtime_layer_name(_ rt: OpaquePointer?, _ index: Int32) -> UnsafePointer<CChar>?
@_silgen_name("ef_runtime_layer_texture")
private func ef_runtime_layer_texture(_ rt: OpaquePointer?, _ index: Int32) -> UnsafePointer<CChar>?
@_silgen_name("ef_runtime_layer_visible")
private func ef_runtime_layer_visible(_ rt: OpaquePointer?, _ index: Int32) -> Int32
@_silgen_name("ef_runtime_bgm")
private func ef_runtime_bgm(_ rt: OpaquePointer?) -> UnsafePointer<CChar>?
@_silgen_name("ef_runtime_se")
private func ef_runtime_se(_ rt: OpaquePointer?) -> UnsafePointer<CChar>?
@_silgen_name("ef_runtime_voice")
private func ef_runtime_voice(_ rt: OpaquePointer?) -> UnsafePointer<CChar>?

// ---- OGG 解码（stb_vorbis；输出 PCM16 WAV）----
@_silgen_name("ef_audio_decode_ogg_to_wav")
private func ef_audio_decode_ogg_to_wav(_ in_path: UnsafePointer<CChar>?, _ out_path: UnsafePointer<CChar>?) -> Int32

// ---- 演出事件 ----
@_silgen_name("ef_runtime_take_shake")
private func ef_runtime_take_shake(_ rt: OpaquePointer?) -> Int32
@_silgen_name("ef_runtime_movie")
private func ef_runtime_movie(_ rt: OpaquePointer?) -> UnsafePointer<CChar>?

@_silgen_name("ef_runtime_get_bgm_volume")
private func ef_runtime_get_bgm_volume(_ rt: OpaquePointer?) -> Float
@_silgen_name("ef_runtime_get_se_volume")
private func ef_runtime_get_se_volume(_ rt: OpaquePointer?) -> Float
@_silgen_name("ef_runtime_get_voice_volume")
private func ef_runtime_get_voice_volume(_ rt: OpaquePointer?) -> Float

@_silgen_name("ef_runtime_error")
private func ef_runtime_error(_ rt: OpaquePointer?) -> UnsafePointer<CChar>?
@_silgen_name("ef_runtime_finished")
private func ef_runtime_finished(_ rt: OpaquePointer?) -> Int32
