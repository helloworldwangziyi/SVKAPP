package com.svkapp.demo

import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.Typeface

// C++ DrawCommand 的 Android 软件执行器。JNI 仅在 begin/end 包围的一次 onDraw 中调用，
// 不在这里推进 Scene 状态；Paint 和 RectF 复用只用于减少逐命令分配。
class CanvasRenderer {
    private var canvas: Canvas? = null
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.FILL }
    private val bounds = RectF()

    fun begin(canvas: Canvas) {
        this.canvas = canvas
    }

    fun end() {
        canvas = null
    }

    @JvmName("drawRect")
    fun drawRect(left: Float, top: Float, right: Float, bottom: Float, color: Int, radius: Float) {
        val target = canvas ?: return
        paint.color = color
        bounds.set(left, top, right, bottom)
        if (radius > 0.0f) target.drawRoundRect(bounds, radius, radius, paint)
        else target.drawRect(bounds, paint)
    }

    @JvmName("drawText")
    fun drawText(
        left: Float,
        top: Float,
        right: Float,
        bottom: Float,
        text: String,
        color: Int,
        textSize: Float,
        align: Int,
        bold: Boolean,
    ) {
        val target = canvas ?: return
        paint.color = color
        paint.textSize = textSize
        paint.typeface = if (bold) Typeface.DEFAULT_BOLD else Typeface.DEFAULT
        paint.textAlign = when (align) {
            1 -> Paint.Align.CENTER
            2 -> Paint.Align.RIGHT
            else -> Paint.Align.LEFT
        }
        val x = when (align) {
            1 -> (left + right) * 0.5f
            2 -> right
            else -> left
        }
        val metrics = paint.fontMetrics
        // 用字体实际 ascent/descent 将单行文字垂直居中，再按 View bounds 裁剪。
        val baseline = (top + bottom - metrics.ascent - metrics.descent) * 0.5f
        val save = target.save()
        target.clipRect(left, top, right, bottom)
        target.drawText(text, x, baseline, paint)
        target.restoreToCount(save)
    }

    @JvmName("drawLine")
    fun drawLine(startX: Float, startY: Float, endX: Float, endY: Float, color: Int, width: Float) {
        val target = canvas ?: return
        paint.color = color
        paint.strokeWidth = width
        target.drawLine(startX, startY, endX, endY, paint)
    }

    @JvmName("pushClip")
    fun pushClip(left: Float, top: Float, right: Float, bottom: Float) {
        val target = canvas ?: return
        target.save()
        target.clipRect(left, top, right, bottom)
    }

    @JvmName("popClip")
    fun popClip() {
        canvas?.restore()
    }

    @JvmName("pushTranslation")
    fun pushTranslation(x: Float, y: Float) {
        val target = canvas ?: return
        target.save()
        target.translate(x, y)
    }

    @JvmName("popTranslation")
    fun popTranslation() {
        canvas?.restore()
    }
}
