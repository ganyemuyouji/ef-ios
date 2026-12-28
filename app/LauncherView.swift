import SwiftUI
import UniformTypeIdentifiers

// 游戏导入与库列表：用户将游戏数据导入后，在此选择并启动
struct LauncherView: View {
    @State private var games: [GameEntry] = []
    @State private var showingImporter = false
    @State private var importMessage: String?

    var body: some View {
        NavigationStack {
            List {
                Section("已导入游戏") {
                    if games.isEmpty {
                        Text("暂无游戏，点击右上角“导入”添加")
                            .foregroundColor(.secondary)
                    } else {
                        ForEach(games) { game in
                            NavigationLink(destination: PlayerViewControllerRepresentable(game: game)) {
                                VStack(alignment: .leading) {
                                    Text(game.title).font(.headline)
                                    Text(game.importedAt, style: .date)
                                        .font(.caption)
                                        .foregroundColor(.secondary)
                                }
                            }
                        }
                    }
                }
            }
            .navigationTitle("ef - the latter tale")
            .toolbar {
                ToolbarItem(placement: .navigationBarTrailing) {
                    Button("导入") { showingImporter = true }
                }
            }
            .fileImporter(
                isPresented: $showingImporter,
                allowedContentTypes: [UTType.folder],
                allowsMultipleSelection: false
            ) { result in
                handleImport(result)
            }
            .alert("导入结果", isPresented: .constant(importMessage != nil)) {
                Button("好") { importMessage = nil }
            } message: {
                Text(importMessage ?? "")
            }
        }
    }

    private func handleImport(_ result: Result<[URL], Error>) {
        switch result {
        case .success(let urls):
            guard let folder = urls.first else { return }
            do {
                // 访问文件夹书签（侧载/文件共享场景下持久化访问权）
                _ = folder.startAccessingSecurityScopedResource()
                let entry = GameEntry(title: folder.lastPathComponent,
                                      path: folder.path,
                                      importedAt: Date())
                games.append(entry)
                saveGames()
            } catch {
                importMessage = "导入失败：\(error.localizedDescription)"
            }
        case .failure(let error):
            importMessage = "导入失败：\(error.localizedDescription)"
        }
    }

    private func saveGames() {
        // 持久化游戏列表到 UserDefaults / Application Support（骨架）
        if let data = try? JSONEncoder().encode(games) {
            UserDefaults.standard.set(data, forKey: "ef.installed_games")
        }
    }
}

struct GameEntry: Identifiable, Codable {
    var id: String { path }
    let title: String
    let path: String
    let importedAt: Date
}

// PlayerViewController 的 SwiftUI 包装：点游戏条目进入真实播放器
struct PlayerViewControllerRepresentable: UIViewControllerRepresentable {
    let game: GameEntry
    func makeUIViewController(context: Context) -> PlayerViewController {
        let vc = PlayerViewController()
        vc.gamePath = game.path
        return vc
    }
    func updateUIViewController(_ uiViewController: PlayerViewController, context: Context) {}
}
