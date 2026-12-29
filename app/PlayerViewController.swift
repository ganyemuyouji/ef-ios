import UIKit
import MetalKit
import AVFoundation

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
        textBox.text = speaker.isEmpty ? text : "\(speaker)\n\(text)"
    }
    EfAudio.shared.assetRoot = assetRoot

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

        // 文字框（对话/旁白，简体中文，系统苹方回退）
        textBox.isEditable = false
        textBox.isSelectable = false
        textBox.backgroundColor = UIColor.black.withAlphaComponent(0.55)
        textBox.textColor = .white
        textBox.font = UIFont.systemFont(ofSize: 22, weight: .regular)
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
        // 单指轻点：推进对话（选择肢由面板按钮回调处理）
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
        alert.addAction(UIAlertAction(title: "存档（槽1）", style: .default) { _ in self.doSave() })
        alert.addAction(UIAlertAction(title: "读档（槽1）", style: .default) { _ in self.doLoad() })
        alert.addAction(UIAlertAction(title: "取消", style: .cancel))
        if let pop = alert.popoverPresentationController { // iPad 上 actionSheet 必须锚定
            pop.sourceView = menuButton
            pop.sourceRect = menuButton.bounds
        }
        present(alert, animated: true)
    }

    // MARK: - 背景渲染与存档

    /// advance 后同步音频（BGM 循环 / 语音 / 音效），由 EfRenderer 调用
    func syncAudio() {
        EfAudio.shared.assetRoot = assetRoot
        EfAudio.shared.syncState()
    }

    /// advance 后按图层状态刷新背景：取第一个可见且非空贴图的层，从 <资产根>/bg/ 读 PNG
    func refreshBackground() {
        let fm = FileManager.default
        for layer in EfFFI.shared.layers where layer.visible && !layer.texture.isEmpty {
            let candidate = assetRoot + "/bg/" + layer.texture
            if fm.fileExists(atPath: candidate), let img = UIImage(contentsOfFile: candidate) {
                backgroundView.image = img
                return
            }
        }
        backgroundView.image = nil // 无可见层：黑屏
    }

    private func savePath() -> String {
        let dir = NSSearchPathForDirectoriesInDomains(.documentDirectory, .userDomainMask, true)[0] + "/saves"
        try? FileManager.default.createDirectory(atPath: dir, withIntermediateDirectories: true)
        return dir + "/slot1.sav"
    }

    private func doSave() {
        let ok = EfFFI.shared.save(slotId: 1, path: savePath())
        showHint(ok ? "已存档（槽1）" : "存档失败")
    }

    private func doLoad() {
        let ok = EfFFI.shared.load(slotId: 1, path: savePath())
        showHint(ok ? "已读档（槽1）——读档恢复全局变量，继续点屏幕推进" : "读档失败（槽1 无存档？）")
    }

    private func showHint(_ text: String) {
        let original = textBox.text
        textBox.text = "【\(text)】"
        DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { [weak self] in
            if self?.textBox.text == "【\(text)】" { self?.textBox.text = original }
        }
    }

    // MARK: - 对外驱动（由 EfFFI / C++ Runtime 调用）
    func showText(_ text: String, speaker: String = "") {
        choicePanel.isHidden = true
        let attributed = speaker.isEmpty ? text : "\(speaker)\n\(text)"
        textBox.text = attributed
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
            c.refreshBackground() // .stage 状态变化后刷新背景层
            c.syncAudio()         // .playBGM/.playSE/.playVoice 状态变化后同步起停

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
