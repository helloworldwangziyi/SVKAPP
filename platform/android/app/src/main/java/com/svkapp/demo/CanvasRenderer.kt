package com.svkapp.demo

import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.RectF
import android.graphics.Typeface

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
}
