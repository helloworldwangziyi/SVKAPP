package com.svkapp.demo

import android.content.Context
import android.view.Choreographer
import android.view.MotionEvent
import android.widget.FrameLayout

// Android 的唯一 Scene 物理宿主，不创建页面或决定导航。
// 合成顺序固定为：主 Canvas（sceneView）→ 系统 Web（webLayer）→ 透明自绘 Overlay。
// Choreographer 只在 core 请求或动画未结束时调度，静止页面不持续空转。
class SceneHostLayout(context: Context) : FrameLayout(context) {
    private val sceneView = NativeSceneView(context)
    private val webLayer = FrameLayout(context)
    private val overlayView = CanvasOverlayView(context)
    private val webComponents = WebComponentHost(
        webLayer,
        { routeId, viewId, height ->
            if (nativePointer != 0L) NativeBridge.nativeSetWebDocumentHeight(nativePointer, routeId, viewId, height)
        },
        { routeId ->
            if (nativePointer != 0L) NativeBridge.nativeWebViewsPrepared(nativePointer, routeId)
        },
    )
    private val choreographer = Choreographer.getInstance()
    private val textMeasurer = TextMeasurer()
    private var nativePointer = 0L
    private var running = false
    private var frameScheduled = false
    private var touchMode = WebInputMode.Native
    private var webTouch: InteractiveWebView? = null
    private var webCancelled = false
    private val frameCallback = Choreographer.FrameCallback { frameTimeNanos ->
        if (running && nativePointer != 0L) {
            // 使用显示帧时间积分惯性，避免 UI 线程回调迟到造成相邻两帧位移忽大忽小。
            // prepare 只生成快照；invalidate 后的系统 onDraw 再读取同一批 Canvas 命令。
            val flags = NativeBridge.nativePrepareFrame(nativePointer, frameTimeNanos / 1e9)
            frameScheduled = false
            // Web 内部滚动帧保留主 Canvas，只移动 Web 并重画每帧都会变化的 Overlay。
            if (flags and NativeBridge.REDRAW_SCENE != 0) sceneView.invalidate()
            overlayView.invalidate()
            if (flags and NativeBridge.NEEDS_FRAME != 0) requestFrame()
        } else {
            frameScheduled = false
        }
    }

    init {
        addView(sceneView, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        addView(webLayer, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        addView(overlayView, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        nativePointer = NativeBridge.nativeCreate(this, resources.displayMetrics.density)
        sceneView.attachNative(nativePointer)
        overlayView.attachNative(nativePointer)
    }

    // 在分发前观察固定宿主坐标，接管的那一帧也传给 core。Web 只接收一次系统 Cancel。
    override fun dispatchTouchEvent(event: MotionEvent): Boolean {
        val action = event.actionMasked
        if (action == MotionEvent.ACTION_DOWN) {
            val web = webComponents.findWebView(event.x, event.y)
            touchMode = web?.inputMode ?: WebInputMode.Scene
            webTouch = web?.takeIf { touchMode == WebInputMode.Coordinated }
            webTouch?.hit = WebHit.Unknown
            webCancelled = false
        }
        val handled = when (touchMode) {
            WebInputMode.Native -> super.dispatchTouchEvent(event)
            WebInputMode.Scene -> sceneView.dispatchTouchEvent(event)
            WebInputMode.Coordinated -> dispatchWebTouch(event)
        }
        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) webTouch = null
        return handled
    }

    private fun dispatchWebTouch(event: MotionEvent): Boolean {
        val web = webTouch ?: return true
        val action = when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> 0
            MotionEvent.ACTION_MOVE -> 1
            MotionEvent.ACTION_UP -> 2
            MotionEvent.ACTION_CANCEL, MotionEvent.ACTION_POINTER_DOWN -> 3
            else -> return true
        }
        val owner = NativeBridge.nativeWebTouch(
            nativePointer, action, event.getPointerId(0), event.x, event.y, event.eventTime / 1000.0, web.hit.ordinal,
        )
        web.owner = GestureOwner.entries[owner]
        if (action == 3) webTouch = null
        if (webCancelled) return true
        // webLayer 与宿主同尺寸同原点。只投递到这一层，避免 Web 拒绝 Down 时再次命中 sceneView。
        if (web.owner != GestureOwner.Scene && action != 3) {
            webLayer.dispatchTouchEvent(event)
            return true
        }
        webCancelled = true
        val cancel = MotionEvent.obtain(event)
        cancel.action = MotionEvent.ACTION_CANCEL
        webLayer.dispatchTouchEvent(cancel)
        cancel.recycle()
        return true
    }

    // 可由 core 的 requestFrame 回调触发；frameScheduled 合并同一 VSync 前的重复请求。
    fun requestFrame() {
        if (running && !frameScheduled) {
            frameScheduled = true
            choreographer.postFrameCallback(frameCallback)
        }
    }

    fun measureText(text: String, textSize: Float, bold: Boolean): Float =
        textMeasurer.measure(text, textSize, bold)

    fun beginWebFrame() = webComponents.beginFrame()

    fun syncWebScroll(routeId: Long, viewId: Long, top: Float, scrollY: Float) =
        webComponents.syncScroll(routeId, viewId, top, scrollY)

    fun syncWebView(
        routeId: Long,
        viewId: Long,
        left: Float,
        top: Float,
        width: Float,
        height: Float,
        clipLeft: Float,
        clipTop: Float,
        clipRight: Float,
        clipBottom: Float,
        html: String,
        scrollY: Float,
        background: Int,
        url: String,
        inputMode: Int,
        inputEnabled: Boolean,
        preload: Boolean,
        transitionPreload: Boolean,
    ) = webComponents.sync(
        routeId, viewId, left, top, width, height, clipLeft, clipTop, clipRight, clipBottom,
        html, scrollY, background, url, inputMode, inputEnabled, preload, transitionPreload,
    )

    fun endWebFrame() = webComponents.endFrame()

    fun handleBack(): Boolean = sceneView.handleBack()

    fun onHostPause() {
        stopFrames()
        webTouch = null
        webComponents.pause()
        sceneView.onHostPause()
    }

    fun onHostResume() {
        running = true
        webComponents.resume()
        sceneView.onHostResume()
        requestFrame()
    }

    fun destroy() {
        // 顺序保证 nativeDestroy 之后不会再有帧、Web 高度回报或 onDraw 使用旧句柄。
        stopFrames()
        webTouch = null
        webComponents.destroy()
        overlayView.destroy()
        sceneView.destroy()
        nativePointer = 0L
    }

    private fun stopFrames() {
        running = false
        choreographer.removeFrameCallback(frameCallback)
        frameScheduled = false
    }
}
