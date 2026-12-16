package com.svkapp.demo

import android.graphics.Paint
import android.graphics.Typeface

// 仅在宿主 UI 线程使用；输入字号和输出宽度均为物理像素。
class TextMeasurer {
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)

    fun measure(text: String, textSize: Float, bold: Boolean): Float {
        paint.textSize = textSize
        paint.typeface = Typeface.create(Typeface.DEFAULT, if (bold) Typeface.BOLD else Typeface.NORMAL)
        return paint.measureText(text)
    }
}
