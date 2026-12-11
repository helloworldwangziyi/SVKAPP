package com.svkapp.demo

import android.graphics.Rect
import android.view.Gravity
import android.view.View
import android.webkit.WebView
import android.webkit.WebViewClient
import android.widget.FrameLayout
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.roundToInt

// 同一 Route 内保持已创建的 WebView，按每帧的 View 身份和绘制顺序更新。
class WebComponentHost(private val container: FrameLayout) {
    private class Entry(val view: WebView) {
        var html: String? = null
        var url: String? = null
        var scrollY = 0
        var background: Int? = null
    }

    private var routeId = 0L
    private val entries = mutableMapOf<Long, Entry>()
    private val seen = mutableListOf<Long>()
    private var mountedOrder = emptyList<Long>()

    fun beginFrame(routeId: Long) {
        if (this.routeId != routeId) {
            destroy()
            this.routeId = routeId
        }
        seen.clear()
    }

    fun sync(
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
    ) {
        seen.add(viewId)
        if (clipRight <= clipLeft || clipBottom <= clipTop) {
            entries[viewId]?.view?.visibility = View.INVISIBLE
            return
        }
        val entry = entries.getOrPut(viewId) { createWebView(viewId) }
        val view = entry.view
        val pixelWidth = width.roundToInt()
        val pixelHeight = height.roundToInt()
        val params = view.layoutParams
        if (params.width != pixelWidth || params.height != pixelHeight) {
            // 描述使用物理左上角坐标，与系统布局方向无关。
            view.layoutParams = FrameLayout.LayoutParams(pixelWidth, pixelHeight, Gravity.TOP or Gravity.LEFT)
        }
        view.translationX = left
        view.translationY = top
        val clip = Rect(
            floor(clipLeft - left).toInt(),
            floor(clipTop - top).toInt(),
            ceil(clipRight - left).toInt(),
            ceil(clipBottom - top).toInt(),
        )
        if (view.clipBounds != clip) view.clipBounds = clip
        if (entry.background != background) {
            entry.background = background
            view.setBackgroundColor(background)
        }
        entry.scrollY = scrollY.roundToInt()
        val remote = url.isNotEmpty()
        if (view.settings.javaScriptEnabled != remote) view.settings.javaScriptEnabled = remote
        if (remote && entry.url != url) {
            entry.url = url
            entry.html = null
            view.loadUrl(url)
        } else if (!remote && (entry.url != null || entry.html != html)) {
            entry.url = null
            entry.html = html
            view.loadDataWithBaseURL(null, html, "text/html", "UTF-8", null)
        }
        if (view.scrollY != entry.scrollY) view.scrollTo(0, entry.scrollY)
        view.visibility = View.VISIBLE
    }

    fun endFrame() {
        for (viewId in entries.keys.toList()) {
            if (viewId !in seen) removeWebView(entries.remove(viewId)!!.view)
        }
        val nextOrder = seen.filter { it in entries }
        if (nextOrder != mountedOrder) {
            for (viewId in nextOrder) entries.getValue(viewId).view.bringToFront()
            mountedOrder = nextOrder
        }
    }

    fun pause() {
        for (entry in entries.values) entry.view.onPause()
    }

    fun resume() {
        for (entry in entries.values) entry.view.onResume()
    }

    fun destroy() {
        val views = entries.values.map { it.view }
        entries.clear()
        seen.clear()
        mountedOrder = emptyList()
        for (view in views) removeWebView(view)
    }

    private fun createWebView(viewId: Long): Entry {
        val view = WebView(container.context)
        view.settings.javaScriptEnabled = false
        view.settings.allowFileAccess = false
        view.settings.allowContentAccess = false
        view.settings.builtInZoomControls = false
        view.settings.displayZoomControls = false
        view.overScrollMode = View.OVER_SCROLL_NEVER
        view.isVerticalScrollBarEnabled = false
        view.isHorizontalScrollBarEnabled = false
        val entry = Entry(view)
        view.webViewClient = object : WebViewClient() {
            override fun onPageFinished(view: WebView, url: String) {
                if (entries[viewId] === entry) view.scrollTo(0, entry.scrollY)
            }
        }
        container.addView(view)
        return entry
    }

    private fun removeWebView(view: WebView) {
        container.removeView(view)
        view.destroy()
    }
}
