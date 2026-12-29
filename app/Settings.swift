import UIKit

// 文字速度（打字机字/秒），UserDefaults 持久化
enum EfTextSettings {
    static var cps: Double {
        get { UserDefaults.standard.object(forKey: "ef.text.cps") as? Double ?? 33 }
        set { UserDefaults.standard.set(newValue, forKey: "ef.text.cps") }
    }
}

// 设置面板：文字速度 + BGM/音效/语音音量（轮 24）
final class SettingsViewController: UIViewController {
    private let stack = UIStackView()
    private var cpsSlider: UISlider!
    private var bgmSlider: UISlider!
    private var seSlider: UISlider!
    private var voiceSlider: UISlider!

    override func viewDidLoad() {
        super.viewDidLoad()
        view.backgroundColor = .black
        title = "设置"
        navigationItem.rightBarButtonItem = UIBarButtonItem(
            title: "完成", style: .done, target: self, action: #selector(close))

        stack.axis = .vertical
        stack.spacing = 18
        stack.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(stack)
        NSLayoutConstraint.activate([
            stack.leadingAnchor.constraint(equalTo: view.leadingAnchor, constant: 32),
            stack.trailingAnchor.constraint(equalTo: view.trailingAnchor, constant: -32),
            stack.topAnchor.constraint(equalTo: view.safeAreaLayoutGuide.topAnchor, constant: 24),
        ])

        cpsSlider = addSlider(title: "文字速度", min: 10, max: 80,
                              value: EfTextSettings.cps, action: #selector(cpsChanged(_:)))
        bgmSlider = addSlider(title: "BGM 音量", min: 0, max: 100,
                              value: Double(EfFFI.shared.bgmVolume) * 100, action: #selector(bgmChanged(_:)))
        seSlider = addSlider(title: "音效音量", min: 0, max: 100,
                             value: Double(EfFFI.shared.seVolume) * 100, action: #selector(seChanged(_:)))
        voiceSlider = addSlider(title: "语音音量", min: 0, max: 100,
                                value: Double(EfFFI.shared.voiceVolume) * 100, action: #selector(voiceChanged(_:)))
    }

    private func addSlider(title: String, min: Double, max: Double,
                           value: Double, action: Selector) -> UISlider {
        let label = UILabel()
        label.text = title
        label.textColor = .white
        label.font = UIFont(name: "HiraginoMincho-ProN-W3", size: 16)
            ?? UIFont.systemFont(ofSize: 16)
        stack.addArrangedSubview(label)
        let s = UISlider()
        s.minimumValue = Float(min); s.maximumValue = Float(max)
        s.value = Float(value)
        s.addTarget(self, action: action, for: .valueChanged)
        stack.addArrangedSubview(s)
        return s
    }

    @objc private func cpsChanged(_ s: UISlider) { EfTextSettings.cps = Double(s.value) }

    @objc private func bgmChanged(_ s: UISlider) {
        EfFFI.shared.setBgmVolume(s.value / 100)
        EfAudio.shared.applyVolumes()
    }

    @objc private func seChanged(_ s: UISlider) {
        EfFFI.shared.setSeVolume(s.value / 100)
        EfAudio.shared.applyVolumes()
    }

    @objc private func voiceChanged(_ s: UISlider) {
        EfFFI.shared.setVoiceVolume(s.value / 100)
        EfAudio.shared.applyVolumes()
    }

    @objc private func close() { dismiss(animated: true) }
}
