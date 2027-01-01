import UIKit
import MetalKit
import AVFoundation
import AVKit

// ef 主游戏页面：Metal 渲染图层/文字/音频，触摸推进、选择肢、菜单
class PlayerViewController: UIViewController {
    private var mtkView: MTKView!
    private lazy var renderer = EfRenderer(controller: self)
    private var tapGesture: UITapGestureRecognizer!
    private var pinchGesture: UIPinchGestureRecognizer!
    private var longPressGesture: UILongPressGestureRecognizer!

    // UI 覆盖层（文字框、选择肢面板、菜单）
    private let textBox = UITextView()
    private let choicePanel = UIStackView()
    private let menuButton = UIButton(type: .system)
    // 背景图层（.stage 贴图；PNG 由 iOS 原生解码，Metal 绘制后续替换）
    private let backgroundView = UIImageView()
    private var assetRoot = ""
    // 立绘/前层容器（.stage 非 * 层；每层一个 UIImageView）
    private let stageContainer = UIView()
    private var spriteViews: [String: UIImageView] = [:]
    // 闪屏层（vista_window* = 原作白闪/黑场转场，显示约 0.25s 即淡出，不持久）
    private let flashView = UIImageView()
    private var flashWork: DispatchWorkItem?
    // 打字机状态
    private var typingTimer: Timer?
    private var typingFull = ""
    private var typingPos = 0
    private var isTyping = false
    // backlog（对话历史，轮 22 用）
    private var backlog: [(String, String)] = []
    // 自动模式（轮 22）
    var autoOn = false
    private var autoTimer: Timer?
    // 视频（轮 23：.movie → AVPlayer；文件已转 H.264/AAC MP4）
    private var movieVC: AVPlayerViewController?
    private var currentMovie: String?

    var gamePath: String = ""

    override func viewDidLoad() {
    super.viewDidLoad()
    view.backgroundColor = .black

    // 资产根目录归一化：用户可能直接选了 scr 文件夹（内含 .sc），此时以其父目录为根
    var root = gamePath
    let fm = FileManager.default
    if !fm.fileExists(atPath: root + "/scr"),
       let entries = try? fm.contentsOfDirectory(atPath: root),
       entries.contains(where: { $0.hasSuffix(".sc") }) {
        root = (root as NSString).deletingLastPathComponent
    }
    assetRoot = root
    EfFFI.shared.setArchives([root])

    // 启动默认脚本
    _ = EfFFI.shared.startScript("300_01")
    // start() 内部已运行至首个 .message 暂停——立即显示该文本，
    // 否则首条对话不上屏，第一次点按会直接跳到第二条（真机实证的"对话不完整"根因）
    if let text = EfFFI.shared.dialogueText, !text.isEmpty {
        let speaker = EfFFI.shared.dialogueSpeaker ?? ""
        startTypewriter(full: speaker.isEmpty ? text : "\(speaker)\n\(text)")
    }
    EfAudio.shared.assetRoot = assetRoot
    EfAudio.shared.syncState()  // 首句语音随文本立即播放（原先要等第一次点按）

        // Metal 视图（后续接入 EfRenderer，由 C++ Runtime 驱动）
        mtkView = MTKView(frame: view.bounds)
        mtkView.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        mtkView.preferredFramesPerSecond = 60
        view.addSubview(mtkView)

        // 背景图层（.stage 贴图 → <资产根>/bg/<名>.png，iOS 原生解码显示）
        backgroundView.contentMode = .scaleAspectFill
        backgroundView.translatesAutoresizingMaskIntoConstraints = false
        view.insertSubview(backgroundView, aboveSubview: mtkView)
        NSLayoutConstraint.activate([
            backgroundView.leadingAnchor.constraint(equalTo: view.leadingAnchor),
            backgroundView.trailingAnchor.constraint(equalTo: view.trailingAnchor),
            backgroundView.topAnchor.constraint(equalTo: view.topAnchor),
            backgroundView.bottomAnchor.constraint(equalTo: view.bottomAnchor),
        ])

        // 立绘/前层容器（背景之上、文字框之下）
        stageContainer.translatesAutoresizingMaskIntoConstraints = false
        view.insertSubview(stageContainer, aboveSubview: backgroundView)
        NSLayoutConstraint.activate([
            stageContainer.leadingAnchor.constraint(equalTo: view.leadingAnchor),
            stageContainer.trailingAnchor.constraint(equalTo: view.trailingAnchor),
            stageContainer.topAnchor.constraint(equalTo: view.topAnchor),
            stageContainer.bottomAnchor.constraint(equalTo: view.bottomAnchor),
        ])

        // 闪屏层（白闪/黑场，短暂显示）
        flashView.contentMode = .scaleToFill
        flashView.isHidden = true
        flashView.translatesAutoresizingMaskIntoConstraints = false
        view.insertSubview(flashView, aboveSubview: stageContainer)
        NSLayoutConstraint.activate([
            flashView.leadingAnchor.constraint(equalTo: view.leadingAnchor),
            flashView.trailingAnchor.constraint(equalTo: view.trailingAnchor),
            flashView.topAnchor.constraint(equalTo: view.topAnchor),
            flashView.bottomAnchor.constraint(equalTo: view.bottomAnchor),
        ])

        // 文字框（对话/旁白，简体中文；明朝体更贴 VN 质感，缺失回退系统体）
        textBox.isEditable = false
        textBox.isSelectable = false
        textBox.backgroundColor = UIColor.black.withAlphaComponent(0.55)
        textBox.textColor = .white
        textBox.font = UIFont(name: "HiraginoMincho-ProN-W3", size: 22)
            ?? UIFont.systemFont(ofSize: 22, weight: .regular)
        textBox.textContainerInset = UIEdgeInsets(top: 24, left: 32, bottom: 24, right: 32)
        textBox.textAlignment = .natural
        textBox.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(textBox)

        // 选择肢面板（隐藏直到有选项）
        choicePanel.axis = .vertical
        choicePanel.alignment = .fill
        choicePanel.spacing = 12
        choicePanel.isHidden = true
        choicePanel.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(choicePanel)

        // 菜单按钮（存档/读档/自动/设置）
        menuButton.setTitle("≡", for: .normal)
        menuButton.titleLabel?.font = UIFont.systemFont(ofSize: 28)
        menuButton.setTitleColor(.white, for: .normal)
        menuButton.backgroundColor = UIColor.white.withAlphaComponent(0.2)
        menuButton.layer.cornerRadius = 8
        menuButton.addTarget(self, action: #selector(openMenu), for: .touchUpInside)
        menuButton.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(menuButton)

        // 手势：轻点推进、双指菜单、长按快进
        tapGesture = UITapGestureRecognizer(target: self, action: #selector(handleTap))
        tapGesture.numberOfTapsRequired = 1
        view.addGestureRecognizer(tapGesture)

        pinchGesture = UIPinchGestureRecognizer(target: self, action: #selector(handlePinch))
        view.addGestureRecognizer(pinchGesture)

        longPressGesture = UILongPressGestureRecognizer(target: self, action: #selector(handleLongPress))
        longPressGesture.minimumPressDuration = 0.6
        view.addGestureRecognizer(longPressGesture)

        // 约束：文字框底部、选择肢居中下方、菜单左上角
        NSLayoutConstraint.activate([
            textBox.leadingAnchor.constraint(equalTo: view.leadingAnchor, constant: 40),
            textBox.trailingAnchor.constraint(equalTo: view.trailingAnchor, constant: -40),
            textBox.bottomAnchor.constraint(equalTo: view.safeAreaLayoutGuide.bottomAnchor, constant: -24),
            textBox.heightAnchor.constraint(equalToConstant: 150),

            choicePanel.leadingAnchor.constraint(equalTo: view.leadingAnchor, constant: 80),
            choicePanel.trailingAnchor.constraint(equalTo: view.trailingAnchor, constant: -80),
            choicePanel.bottomAnchor.constraint(equalTo: textBox.topAnchor, constant: -24),

            menuButton.topAnchor.constraint(equalTo: view.safeAreaLayoutGuide.topAnchor, constant: 16),
            menuButton.leadingAnchor.constraint(equalTo: view.leadingAnchor, constant: 16),
            menuButton.widthAnchor.constraint(equalToConstant: 56),
            menuButton.heightAnchor.constraint(equalToConstant: 56),
        ])
    }

    override func viewDidLayoutSubviews() {
        super.viewDidLayoutSubviews()
        renderer.updateSize(view.bounds.size)
    }

    // MARK: - 手势
    @objc private func handleTap() {
        // 打字中：先补完全文；再点才推进（galgame 惯例）
        if isTyping { finishTyping(); return }
        renderer.advanceScript()
    }

    @objc private func handlePinch(_ g: UIPinchGestureRecognizer) {
        // 双指：打开菜单（双指点击/分开）
        if g.state == .began {
            openMenu()
        }
    }

    @objc private func handleLongPress(_ g: UILongPressGestureRecognizer) {
        // 长按：快进
        renderer.setFastForward(g.state == .began)
    }

    @objc private func openMenu() {
        let alert = UIAlertController(title: "菜单", message: nil, preferredStyle: .actionSheet)
        alert.addAction(UIAlertAction(title: "对话记录", style: .default) { _ in self.showBacklog() })
        alert.addAction(UIAlertAction(title: "存档", style: .default) { _ in self.pickSlot(save: true) })
        alert.addAction(UIAlertAction(title: "读档", style: .default) { _ in self.pickSlot(save: false) })
        alert.addAction(UIAlertAction(title: "自动模式：\(autoOn ? "开" : "关")",
                                      style: .default) { _ in
            self.autoOn.toggle()
            self.autoTimer?.invalidate()
            if self.autoOn { self.scheduleAutoAdvance() }
            self.showHint("自动模式：\(self.autoOn ? "开" : "关")")
        })
        alert.addAction(UIAlertAction(title: "设置", style: .default) { _ in
            self.present(UINavigationController(rootViewController: SettingsViewController()),
                         animated: true)
        })
        alert.addAction(UIAlertAction(title: "取消", style: .cancel))
        if let pop = alert.popoverPresentationController { // iPad 上 actionSheet 必须锚定
            pop.sourceView = menuButton
            pop.sourceRect = menuButton.bounds
        }
        present(alert, animated: true)
    }

    private func pickSlot(save: Bool) {
        let alert = UIAlertController(title: save ? "存档到…" : "读取…", message: nil,
                                      preferredStyle: .actionSheet)
        for slot in 1...3 {
            alert.addAction(UIAlertAction(title: "槽\(slot)", style: .default) { _ in
                save ? self.doSave(slot) : self.doLoad(slot)
            })
        }
        alert.addAction(UIAlertAction(title: "取消", style: .cancel))
        if let pop = alert.popoverPresentationController {
            pop.sourceView = menuButton
            pop.sourceRect = menuButton.bounds
        }
        present(alert, animated: true)
    }

    private func showBacklog() {
        let vc = BacklogViewController()
        vc.items = backlog
        let nav = UINavigationController(rootViewController: vc)
        nav.modalPresentationStyle = .pageSheet
        present(nav, animated: true)
    }

    // MARK: - 背景渲染与存档

    /// advance 后同步音频（BGM 循环 / 语音 / 音效），由 EfRenderer 调用
    func syncAudio() {
        EfAudio.shared.assetRoot = assetRoot
        EfAudio.shared.syncState()
        syncMovie()
    }

    /// 每次 advance 完成后的调度点（由 EfRenderer 调用）
    func onAdvanced() {
        if !isTyping { scheduleAutoAdvance() }
    }

    /// 自动模式：全文显示完且无选择肢时，按文本长度定时推进
    private func scheduleAutoAdvance() {
        autoTimer?.invalidate()
        autoTimer = nil
        guard autoOn, !isTyping, choicePanel.isHidden else { return }
        let delay = min(2.5, 0.8 + Double(textBox.text?.count ?? 0) * 0.04)
        autoTimer = Timer.scheduledTimer(withTimeInterval: delay, repeats: false) { [weak self] _ in
            guard let self = self, self.autoOn, !self.isTyping else { return }
            _ = self.renderer.advanceScript()
        }
    }

    /// .movie 状态变化 → 播放/关闭视频（优先转码后的 .mp4，兼容原 .avi 名）
    func syncMovie() {
        let m = EfFFI.shared.movieFile
        guard m != currentMovie else { return }
        currentMovie = m
        guard let name = m, !name.isEmpty else { dismissMovie(); return }
        let base = (name as NSString).deletingPathExtension
        let candidates = [assetRoot + "/mov/" + base + ".mp4", assetRoot + "/mov/" + name]
        guard let path = candidates.first(where: { FileManager.default.fileExists(atPath: $0) }) else { return }
        let pvc = AVPlayerViewController()
        let player = AVPlayer(url: URL(fileURLWithPath: path))
        pvc.player = player
        movieVC = pvc
        present(pvc, animated: true) { player.play() }
        NotificationCenter.default.addObserver(self, selector: #selector(movieEnded(_:)),
                                               name: .AVPlayerItemDidPlayToEndTime,
                                               object: player.currentItem)
    }

    @objc private func movieEnded(_ n: Notification) {
        dismissMovie()
        _ = renderer.advanceScript()  // 播完自动推进
    }

    private func dismissMovie() {
        movieVC?.player?.pause()
        movieVC?.dismiss(animated: true)
        movieVC = nil
    }

    /// advance 后按图层状态刷新画面："*" 层=背景（crossfade），其余层=立绘（bg/→st/→sys/ 找图，等比贴底）；
    /// 同时消费 .shakeScreen 抖动请求
    func refreshStage() {
        if EfFFI.shared.takeShake() { playShake() }
        let fm = FileManager.default
        var seen = Set<String>()
        for layer in EfFFI.shared.layers {
            seen.insert(layer.name)
            if layer.name == "*" {
                setBackground(layer.visible ? layer.texture : "", fm: fm)
                continue
            }
            // vista_window* 是原作的白闪/黑场转场层（贴图=WHITE/BLACK/事件图），
            // 显示约 0.25s 后淡出；若当持久图层会变成盖住画面的黑块（真机实证）
            if layer.name == "vista_window.png" || layer.name == "vista_window2.png" {
                if layer.visible { flashOverlay(layer.texture, fm: fm) }
                continue
            }
            let v = spriteView(for: layer.name)
            guard layer.visible, !layer.texture.isEmpty,
                  let path = resolveTexture(layer.texture, fm: fm),
                  let img = UIImage(contentsOfFile: path) else {
                if v.image != nil {
                    UIView.transition(with: v, duration: 0.35,
                                      options: [.transitionCrossDissolve]) { v.image = nil }
                }
                continue
            }
            UIView.transition(with: v, duration: 0.35,
                              options: [.transitionCrossDissolve]) { v.image = img }
        }
        // 已消失的层淡出清理
        for (name, v) in spriteViews where !seen.contains(name) && v.image != nil {
            UIView.transition(with: v, duration: 0.35,
                              options: [.transitionCrossDissolve]) { v.image = nil }
        }
    }

    /// 白闪/黑场：短暂显示后淡出
    private func flashOverlay(_ tex: String, fm: FileManager) {
        guard !tex.isEmpty, tex != "*", let path = resolveTexture(tex, fm: fm),
              let img = UIImage(contentsOfFile: path) else { return }
        flashView.image = img
        flashView.isHidden = false
        flashWork?.cancel()
        let work = DispatchWorkItem { [weak self] in
            guard let self = self else { return }
            UIView.transition(with: self.flashView, duration: 0.3,
                              options: [.transitionCrossDissolve]) { self.flashView.isHidden = true }
        }
        flashWork = work
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.25, execute: work)
    }

    private func setBackground(_ tex: String, fm: FileManager) {
        var img: UIImage?
        if !tex.isEmpty, let path = resolveTexture(tex, fm: fm) {
            img = UIImage(contentsOfFile: path)
        }
        if backgroundView.image !== img {
            UIView.transition(with: backgroundView, duration: 0.35,
                              options: [.transitionCrossDissolve]) { self.backgroundView.image = img }
        }
    }

    /// 贴图解析顺序：bg/（背景与立绘主体）→ st/（角色差分库）→ sys/
    private func resolveTexture(_ name: String, fm: FileManager) -> String? {
        for dir in ["bg", "st", "sys"] {
            let p = assetRoot + "/" + dir + "/" + name
            if fm.fileExists(atPath: p) { return p }
        }
        return nil
    }

    private func spriteView(for name: String) -> UIImageView {
        if let v = spriteViews[name] { return v }
        let v = UIImageView()
        v.contentMode = .scaleAspectFit
        v.translatesAutoresizingMaskIntoConstraints = false
        stageContainer.addSubview(v)
        NSLayoutConstraint.activate([
            v.leadingAnchor.constraint(equalTo: stageContainer.leadingAnchor),
            v.trailingAnchor.constraint(equalTo: stageContainer.trailingAnchor),
            v.topAnchor.constraint(equalTo: stageContainer.topAnchor),
            v.bottomAnchor.constraint(equalTo: stageContainer.bottomAnchor),
        ])
        spriteViews[name] = v
        return v
    }

    private func playShake() {
        let anim = CABasicAnimation(keyPath: "position")
        anim.duration = 0.04
        anim.repeatCount = 8
        anim.autoreverses = true
        anim.fromValue = NSValue(cgPoint: CGPoint(x: view.center.x - 8, y: view.center.y))
        anim.toValue = NSValue(cgPoint: CGPoint(x: view.center.x + 8, y: view.center.y))
        view.layer.add(anim, forKey: "shake")
    }

    // MARK: - 打字机（轮 21）

    private func startTypewriter(full: String) {
        typingTimer?.invalidate()
        typingFull = full
        typingPos = 0
        isTyping = true
        textBox.text = ""
        typingTimer = Timer.scheduledTimer(withTimeInterval: 1.0 / max(EfTextSettings.cps, 5), repeats: true) { [weak self] t in
            guard let self = self else { t.invalidate(); return }
            self.typingPos += 1
            guard self.typingPos < self.typingFull.count else { self.finishTyping(); return }
            let idx = self.typingFull.index(self.typingFull.startIndex, offsetBy: self.typingPos)
            self.textBox.text = String(self.typingFull[..<idx])
        }
    }

    private func finishTyping() {
        typingTimer?.invalidate()
        typingTimer = nil
        isTyping = false
        textBox.text = typingFull
        scheduleAutoAdvance()
    }

    private func savePath(_ slot: Int) -> String {
        let dir = NSSearchPathForDirectoriesInDomains(.documentDirectory, .userDomainMask, true)[0] + "/saves"
        try? FileManager.default.createDirectory(atPath: dir, withIntermediateDirectories: true)
        return dir + "/slot\(slot).sav"
    }

    private func doSave(_ slot: Int) {
        let ok = EfFFI.shared.save(slotId: slot, path: savePath(slot))
        showHint(ok ? "已存档（槽\(slot)）" : "存档失败")
    }

    private func doLoad(_ slot: Int) {
        let ok = EfFFI.shared.load(slotId: slot, path: savePath(slot))
        guard ok else {
            showHint("读档失败（槽\(slot) 无存档或格式错误）")
            return
        }
        // 读档后同步 UI：文本/画面/音频按存档状态恢复
        if let text = EfFFI.shared.dialogueText, !text.isEmpty {
            let speaker = EfFFI.shared.dialogueSpeaker ?? ""
            finishTyping()
            textBox.text = speaker.isEmpty ? text : "\(speaker)\n\(text)"
        }
        refreshStage()
        syncAudio()
        showHint("已读档（槽\(slot)）")
    }

    private func showHint(_ text: String) {
        finishTyping()
        let original = textBox.text
        textBox.text = "【\(text)】"
        DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { [weak self] in
            if self?.textBox.text == "【\(text)】" { self?.textBox.text = original }
        }
    }

    // MARK: - 对外驱动（由 EfFFI / C++ Runtime 调用）
    func showText(_ text: String, speaker: String = "") {
        choicePanel.isHidden = true
        backlog.append((speaker, text))          // 对话历史（backlog）
        if backlog.count > 200 { backlog.removeFirst(backlog.count - 200) }
        startTypewriter(full: speaker.isEmpty ? text : "\(speaker)\n\(text)")
    }

    func showChoices(_ choices: [String], onSelect: @escaping (Int) -> Void) {
        choicePanel.arrangedSubviews.forEach { $0.removeFromSuperview() }
        for (i, c) in choices.enumerated() {
            let btn = UIButton(type: .system)
            btn.setTitle(c, for: .normal)
            btn.titleLabel?.font = UIFont.systemFont(ofSize: 20)
            btn.setTitleColor(.white, for: .normal)
            btn.backgroundColor = UIColor.white.withAlphaComponent(0.15)
            btn.layer.cornerRadius = 10
            btn.contentEdgeInsets = UIEdgeInsets(top: 12, left: 20, bottom: 12, right: 20)
            btn.tag = i
            btn.addTarget(self, action: #selector(choiceTapped(_:)), for: .touchUpInside)
            choicePanel.addArrangedSubview(btn)
        }
        choicePanel.isHidden = false
        // 记录回调（简化：单例式）
        choiceCallback = onSelect
    }

    private var choiceCallback: ((Int) -> Void)?

    @objc private func choiceTapped(_ sender: UIButton) {
        choiceCallback?(sender.tag)
        choicePanel.isHidden = true
    }

    // 供 Metal 渲染线程调用的占位（后续接入 C++ EfRenderer）
    final class EfRenderer {
        weak var controller: PlayerViewController?

        init(controller: PlayerViewController) {
            self.controller = controller
        }

        func updateSize(_ size: CGSize) {}

        /// 单次轻点推进：向 C++ Runtime 发起一次 advance，并按结果刷新 UI。
        /// 返回 true 表示仍在推进中，false 表示已暂停（等待用户/计时）或结束。
        func advanceScript() -> Bool {
            guard let c = controller else { return false }
            let advanced = EfFFI.shared.advance()
            if !advanced {
                // 推进失败（跳转错误等）或已到结局：明确提示，不再原地空转
                let err = EfFFI.shared.errorMessage
                c.showHint(err.isEmpty ? "已到结局" : "推进出错：" + err)
                return false
            }
            c.refreshStage()  // .stage 图层变化刷新画面（背景/立绘 crossfade）+ 消费 shake
            c.syncAudio()     // .playBGM/.playSE/.playVoice 状态变化后同步起停
            c.onAdvanced()    // 自动模式调度

            // 显示当前对话文本（若有）
            if let text = EfFFI.shared.dialogueText, !text.isEmpty {
                let speaker = EfFFI.shared.dialogueSpeaker ?? ""
                c.showText(text, speaker: speaker)
            }

            // 若有选择肢，展示选择面板；选中后记录并再次推进以执行跳转
            let count = EfFFI.shared.choiceCount
            if count > 0 {
                var choices: [String] = []
                for i in 0..<count {
                    if let t = EfFFI.shared.choiceText(at: i) { choices.append(t) }
                }
                c.showChoices(choices) { [weak self] index in
                    EfFFI.shared.selectChoice(index)
                    _ = self?.advanceScript()
                }
            }

            return advanced
        }

        func setFastForward(_ on: Bool) {}
    }
}
