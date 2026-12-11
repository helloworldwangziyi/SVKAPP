package com.svkapp.demo

import android.graphics.Rect
import android.view.MotionEvent
import android.view.View
import android.webkit.WebView
import android.widget.FrameLayout
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.roundToInt

class WebComponentHost(
    private val container: FrameLayout,
    private val inputTarget: NativeSceneView,
) {
    private var webView: WebView? = null
    private var routeId = 0L
    private var viewId = 0L
    private var loadedHtml: String? = null
    private var destroyed = false

    fun sync(
        routeId: Long,
        viewId: Long,
        left: Float,
        top: Float,
        right: Float,
        bottom: Float,
        clipLeft: Float,
        clipTop: Float,
        clipRight: Float,
        clipBottom: Float,
        html: String,
        scrollY: Float,
    ) {
        if (destroyed) return
        if (this.routeId != routeId || this.viewId != viewId) {
            destroyWebView()
            this.routeId = routeId
            this.viewId = viewId
        }
        val view = webView ?: createWebView()
        view.layoutParams = FrameLayout.LayoutParams(
            (right - left).roundToInt(),
            (bottom - top).roundToInt(),
        ).apply {
            leftMargin = left.roundToInt()
            topMargin = top.roundToInt()
        }
        view.clipBounds = Rect(
            floor(clipLeft - left).toInt(),
            floor(clipTop - top).toInt(),
            ceil(right - left + clipRight - right).toInt(),
            ceil(bottom - top + clipBottom - bottom).toInt(),
        )
        if (loadedHtml != html) {
            view.loadDataWithBaseURL(null, html, "text/html", "UTF-8", null)
            loadedHtml = html
        }
        view.scrollTo(0, scrollY.roundToInt())
        view.visibility = View.VISIBLE
    }

    fun hide(routeId: Long) {
        if (destroyed) return
        if (this.routeId != routeId) {
            destroyWebView()
            this.routeId = routeId
            this.viewId = 0L
        }
        webView?.visibility = View.GONE
    }

    fun pause() {
        webView?.onPause()
    }

    fun resume() {
        webView?.onResume()
    }

    fun destroy() {
        if (destroyed) return
        destroyed = true
        destroyWebView()
    }

    private fun createWebView(): WebView {
        val view = WebView(container.context)
        view.settings.javaScriptEnabled = false
        view.settings.allowFileAccess = false
        view.settings.allowContentAccess = false
        view.settings.builtInZoomControls = false
        view.settings.displayZoomControls = false
        view.overScrollMode = View.OVER_SCROLL_NEVER
        view.isVerticalScrollBarEnabled = false
        view.isHorizontalScrollBarEnabled = false
        view.setOnTouchListener { _, event ->
            val forwarded = MotionEvent.obtain(event)
            forwarded.offsetLocation(view.left.toFloat(), view.top.toFloat())
            try {
                inputTarget.dispatchTouchEvent(forwarded)
            } finally {
                forwarded.recycle()
            }
            true
        }
        container.addView(view, 1)
        webView = view
        return view
    }

    private fun destroyWebView() {
        val view = webView ?: return
        view.setOnTouchListener(null)
        container.removeView(view)
        view.destroy()
        webView = null
        loadedHtml = null
    }
}
