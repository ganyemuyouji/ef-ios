import UIKit

// 对话记录（backlog）：最近 200 条，最新在底部，进入时自动滚到底
final class BacklogViewController: UITableViewController {
    var items: [(String, String)] = []

    override func viewDidLoad() {
        super.viewDidLoad()
        title = "对话记录"
        view.backgroundColor = .black
        tableView.separatorStyle = .none
        tableView.rowHeight = UITableView.automaticDimension
        tableView.estimatedRowHeight = 60
        navigationItem.rightBarButtonItem = UIBarButtonItem(
            title: "完成", style: .done,
            target: self, action: #selector(close))
        if !items.isEmpty {
            tableView.scrollToRow(at: IndexPath(row: items.count - 1, section: 0),
                                  at: .bottom, animated: false)
        }
    }

    @objc private func close() { dismiss(animated: true) }

    override func tableView(_ tableView: UITableView, numberOfRowsInSection section: Int) -> Int {
        items.count
    }

    override func tableView(_ tableView: UITableView, cellForRowAt indexPath: IndexPath) -> UITableViewCell {
        let cell = tableView.dequeueReusableCell(withIdentifier: "cell")
            ?? UITableViewCell(style: .subtitle, reuseIdentifier: "cell")
        let (speaker, text) = items[indexPath.row]
        cell.textLabel?.text = speaker.isEmpty ? "　" : speaker
        cell.textLabel?.font = UIFont(name: "HiraginoMincho-ProN-W3", size: 15)
            ?? UIFont.boldSystemFont(ofSize: 15)
        cell.textLabel?.textColor = .lightGray
        cell.detailTextLabel?.text = text
        cell.detailTextLabel?.font = UIFont(name: "HiraginoMincho-ProN-W3", size: 17)
            ?? UIFont.systemFont(ofSize: 17)
        cell.detailTextLabel?.textColor = .white
        cell.detailTextLabel?.numberOfLines = 0
        cell.backgroundColor = .black
        return cell
    }
}
