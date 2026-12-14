package com.svkapp.demo

import android.app.Activity
import android.graphics.Color
import android.os.Build
import android.os.Bundle
import android.view.View
import android.window.OnBackInvokedDispatcher

// 系统引导壳只负责窗口、返回和前后台转发；首页与 Route 栈由公共 C++ createApplication 创建。
class MainActivity : Activity() {
    private lateinit var sceneHost: SceneHostLayout

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        configureWindow()
        sceneHost = SceneHostLayout(this)
        setContentView(sceneHost)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
            onBackInvokedDispatcher.registerOnBackInvokedCallback(
                OnBackInvokedDispatcher.PRIORITY_DEFAULT
            ) {
                if (!sceneHost.handleBack()) finish()
            }
        }
    }

    private fun configureWindow() {
        window.statusBarColor = Color.TRANSPARENT
        window.navigationBarColor = Color.WHITE
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.setDecorFitsSystemWindows(false)
        } else {
            @Suppress("DEPRECATION")
            window.decorView.systemUiVisibility = (
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
                    View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or
                    View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                )
        }
    }

    override fun onResume() {
        super.onResume()
        if (::sceneHost.isInitialized) sceneHost.onHostResume()
    }

    override fun onPause() {
        if (::sceneHost.isInitialized) sceneHost.onHostPause()
        super.onPause()
    }

    @Deprecated("Deprecated in Java")
    @Suppress("DEPRECATION")
    override fun onBackPressed() {
        if (!::sceneHost.isInitialized || !sceneHost.handleBack()) super.onBackPressed()
    }

    override fun onDestroy() {
        // 先停帧、释放 Web 和 JNI 宿主，再让 Activity 销毁系统窗口。
        if (::sceneHost.isInitialized) sceneHost.destroy()
        super.onDestroy()
    }
}
