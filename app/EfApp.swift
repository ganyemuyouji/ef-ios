import SwiftUI

@main
struct EfApp: App {
    @UIApplicationDelegateAdaptor(AppDelegate.self) var delegate

    var body: some Scene {
        WindowGroup {
            LauncherView()
        }
    }
}

class AppDelegate: NSObject, UIApplicationDelegate {
    func application(_ application: UIApplication,
                     supportedInterfaceOrientationsFor window: UIWindow?)
        -> UIInterfaceOrientationMask {
        // ef 为横屏游戏，锁定横屏
        return [.landscapeLeft, .landscapeRight]
    }

    func applicationDidEnterBackground(_ application: UIApplication) {
        // 后台时暂停音频与剧情推进（交给 Runtime）
    }

    func applicationWillEnterForeground(_ application: UIApplication) {
        // 前台恢复
    }
}
