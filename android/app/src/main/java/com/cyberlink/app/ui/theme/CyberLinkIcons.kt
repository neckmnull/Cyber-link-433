package com.cyberlink.app.ui.theme

import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathFillType
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.graphics.vector.path
import androidx.compose.ui.unit.dp

/**
 * Crisp 24dp Material Symbols-style vector icons (outlined + filled active nav variants,
 * with autoMirror = true on directional icons).
 */
object CyberLinkIcons {
    private fun strokeIcon(
        name: String,
        autoMirror: Boolean = false,
        block: ImageVector.Builder.() -> Unit,
    ): ImageVector = ImageVector.Builder(
        name = name,
        defaultWidth = 24.dp,
        defaultHeight = 24.dp,
        viewportWidth = 24f,
        viewportHeight = 24f,
        autoMirror = autoMirror,
    ).apply(block).build()

    private fun ImageVector.Builder.strokePath(vararg ops: ImageVector.Builder.() -> Unit) {
        ops.forEach { it() }
    }

    private fun ImageVector.Builder.line(pathBlock: androidx.compose.ui.graphics.vector.PathBuilder.() -> Unit) {
        path(
            fill = null,
            stroke = SolidColor(Color.Black),
            strokeLineWidth = 1.9f,
            strokeLineCap = StrokeCap.Round,
            strokeLineJoin = StrokeJoin.Round,
            pathBuilder = pathBlock,
        )
    }

    private fun ImageVector.Builder.filled(pathBlock: androidx.compose.ui.graphics.vector.PathBuilder.() -> Unit) {
        path(
            fill = SolidColor(Color.Black),
            stroke = null,
            pathBuilder = pathBlock,
        )
    }

    val ChatOutlined: ImageVector by lazy {
        strokeIcon("ChatOutlined") {
            line {
                moveTo(4f, 5f); lineTo(20f, 5f); lineTo(20f, 16f); lineTo(9f, 16f); lineTo(4f, 20f); close()
                moveTo(8f, 9.5f); lineTo(16f, 9.5f)
                moveTo(8f, 12.5f); lineTo(13f, 12.5f)
            }
        }
    }

    val ChatFilled: ImageVector by lazy {
        strokeIcon("ChatFilled") {
            filled {
                moveTo(4f, 4f); lineTo(20f, 4f)
                arcTo(2f, 2f, 0f, false, true, 22f, 6f)
                lineTo(22f, 16f)
                arcTo(2f, 2f, 0f, false, true, 20f, 18f)
                lineTo(8.5f, 18f); lineTo(3.5f, 21.5f); lineTo(3.5f, 18f)
                arcTo(2f, 2f, 0f, false, true, 2f, 16f)
                lineTo(2f, 6f)
                arcTo(2f, 2f, 0f, false, true, 4f, 4f); close()
            }
        }
    }

    val CompassOutlined: ImageVector by lazy {
        strokeIcon("CompassOutlined") {
            line {
                moveTo(12f, 3f); arcTo(9f, 9f, 0f, true, false, 12f, 21f); arcTo(9f, 9f, 0f, true, false, 12f, 3f)
                moveTo(15.6f, 8.4f); lineTo(13.6f, 13.6f); lineTo(8.4f, 15.6f); lineTo(10.4f, 10.4f); close()
            }
        }
    }

    val CompassFilled: ImageVector by lazy {
        strokeIcon("CompassFilled") {
            path(fill = SolidColor(Color.Black), pathFillType = PathFillType.EvenOdd) {
                moveTo(12f, 2f); arcTo(10f, 10f, 0f, true, false, 12f, 22f); arcTo(10f, 10f, 0f, true, false, 12f, 2f); close()
                moveTo(16.2f, 7.8f); lineTo(13.8f, 13.8f); lineTo(7.8f, 16.2f); lineTo(10.2f, 10.2f); close()
            }
        }
    }

    val RadioOutlined: ImageVector by lazy {
        strokeIcon("RadioOutlined") {
            line {
                moveTo(8f, 3f); lineTo(8f, 8f)
                moveTo(6f, 8f); lineTo(18f, 8f); arcTo(2f, 2f, 0f, false, true, 20f, 10f)
                lineTo(20f, 19f); arcTo(2f, 2f, 0f, false, true, 18f, 21f)
                lineTo(6f, 21f); arcTo(2f, 2f, 0f, false, true, 4f, 19f)
                lineTo(4f, 10f); arcTo(2f, 2f, 0f, false, true, 6f, 8f)
                moveTo(8f, 13f); lineTo(16f, 13f)
                moveTo(8f, 17f); lineTo(11f, 17f)
            }
        }
    }

    val RadioFilled: ImageVector by lazy {
        strokeIcon("RadioFilled") {
            line { moveTo(8f, 3f); lineTo(8f, 8f) }
            filled {
                moveTo(6f, 7.5f); lineTo(18f, 7.5f); arcTo(2.5f, 2.5f, 0f, false, true, 20.5f, 10f)
                lineTo(20.5f, 19f); arcTo(2.5f, 2.5f, 0f, false, true, 18f, 21.5f)
                lineTo(6f, 21.5f); arcTo(2.5f, 2.5f, 0f, false, true, 3.5f, 19f)
                lineTo(3.5f, 10f); arcTo(2.5f, 2.5f, 0f, false, true, 6f, 7.5f); close()
            }
        }
    }

    val Back: ImageVector by lazy {
        strokeIcon("Back", autoMirror = true) {
            line { moveTo(19f, 12f); lineTo(5f, 12f); moveTo(11f, 6f); lineTo(5f, 12f); lineTo(11f, 18f) }
        }
    }

    val Send: ImageVector by lazy {
        strokeIcon("Send", autoMirror = true) {
            line { moveTo(4f, 12f); lineTo(20f, 4f); lineTo(14f, 20f); lineTo(11f, 13f); close() }
        }
    }

    val ChevronRight: ImageVector by lazy {
        strokeIcon("ChevronRight", autoMirror = true) {
            line { moveTo(9f, 6f); lineTo(15f, 12f); lineTo(9f, 18f) }
        }
    }

    val Search: ImageVector by lazy {
        strokeIcon("Search") {
            line {
                moveTo(11f, 4f); arcTo(7f, 7f, 0f, true, false, 11f, 18f); arcTo(7f, 7f, 0f, true, false, 11f, 4f)
                moveTo(20f, 20f); lineTo(16f, 16f)
            }
        }
    }

    val Lock: ImageVector by lazy {
        strokeIcon("Lock") {
            line {
                moveTo(6f, 11f); lineTo(18f, 11f); lineTo(18f, 20f); lineTo(6f, 20f); close()
                moveTo(9f, 11f); lineTo(9f, 7f); arcTo(3f, 3f, 0f, false, true, 15f, 7f); lineTo(15f, 11f)
            }
        }
    }

    val Attach: ImageVector by lazy {
        strokeIcon("Attach") {
            line {
                moveTo(20f, 11.5f); lineTo(11.8f, 19.7f)
                arcTo(5f, 5f, 0f, false, true, 4.8f, 12.7f)
                lineTo(13.3f, 4.2f)
                arcTo(3.3f, 3.3f, 0f, false, true, 18f, 8.9f)
                lineTo(9.6f, 17.3f)
                arcTo(1.7f, 1.7f, 0f, false, true, 7.2f, 14.9f)
                lineTo(14.9f, 7.2f)
            }
        }
    }

    val QuickGrid: ImageVector by lazy {
        strokeIcon("QuickGrid") {
            line {
                moveTo(4f, 4f); lineTo(10.5f, 4f); lineTo(10.5f, 10.5f); lineTo(4f, 10.5f); close()
                moveTo(13.5f, 4f); lineTo(20f, 4f); lineTo(20f, 10.5f); lineTo(13.5f, 10.5f); close()
                moveTo(4f, 13.5f); lineTo(10.5f, 13.5f); lineTo(10.5f, 20f); lineTo(4f, 20f); close()
                moveTo(13.5f, 13.5f); lineTo(20f, 13.5f); lineTo(20f, 20f); lineTo(13.5f, 20f); close()
            }
        }
    }

    val Timer: ImageVector by lazy {
        strokeIcon("Timer") {
            line {
                moveTo(9f, 2.5f); lineTo(15f, 2.5f)
                moveTo(12f, 5.5f); arcTo(7.5f, 7.5f, 0f, true, false, 12f, 20.5f); arcTo(7.5f, 7.5f, 0f, true, false, 12f, 5.5f)
                moveTo(12f, 9.5f); lineTo(12f, 13f); lineTo(14.5f, 14.5f)
            }
        }
    }

    val Check: ImageVector by lazy {
        strokeIcon("Check") { line { moveTo(5f, 12.5f); lineTo(9.5f, 17f); lineTo(19f, 7.5f) } }
    }

    val DoubleCheck: ImageVector by lazy {
        strokeIcon("DoubleCheck") {
            line {
                moveTo(2f, 12.5f); lineTo(6.5f, 17f); lineTo(16f, 7.5f)
                moveTo(11f, 16f); lineTo(12f, 17f); lineTo(21.5f, 7.5f)
            }
        }
    }

    val Clock: ImageVector by lazy {
        strokeIcon("Clock") {
            line {
                moveTo(12f, 3f); arcTo(9f, 9f, 0f, true, false, 12f, 21f); arcTo(9f, 9f, 0f, true, false, 12f, 3f)
                moveTo(12f, 7f); lineTo(12f, 12f); lineTo(15f, 14f)
            }
        }
    }

    val Alert: ImageVector by lazy {
        strokeIcon("Alert") {
            line {
                moveTo(12f, 3f); arcTo(9f, 9f, 0f, true, false, 12f, 21f); arcTo(9f, 9f, 0f, true, false, 12f, 3f)
                moveTo(12f, 7.5f); lineTo(12f, 13.5f)
                moveTo(12f, 16.5f); lineTo(12f, 16.6f)
            }
        }
    }

    val Pin: ImageVector by lazy {
        strokeIcon("Pin") {
            line {
                moveTo(12f, 21f); curveTo(12f, 21f, 5f, 14.8f, 5f, 10f)
                arcTo(7f, 7f, 0f, false, true, 19f, 10f)
                curveTo(19f, 14.8f, 12f, 21f, 12f, 21f); close()
                moveTo(12f, 7.5f); arcTo(2.5f, 2.5f, 0f, true, false, 12f, 12.5f); arcTo(2.5f, 2.5f, 0f, true, false, 12f, 7.5f)
            }
        }
    }

    val Pen: ImageVector by lazy {
        strokeIcon("Pen") {
            line {
                moveTo(4f, 20f); lineTo(8f, 19f); lineTo(19f, 8f); lineTo(16f, 5f); lineTo(5f, 16f); close()
                moveTo(14f, 7f); lineTo(17f, 10f)
            }
        }
    }

    val Sos: ImageVector by lazy {
        strokeIcon("Sos") {
            line {
                moveTo(12f, 3f); arcTo(9f, 9f, 0f, true, false, 12f, 21f); arcTo(9f, 9f, 0f, true, false, 12f, 3f)
                moveTo(12f, 8f); arcTo(4f, 4f, 0f, true, false, 12f, 16f); arcTo(4f, 4f, 0f, true, false, 12f, 8f)
                moveTo(5.6f, 5.6f); lineTo(9.2f, 9.2f)
                moveTo(14.8f, 14.8f); lineTo(18.4f, 18.4f)
                moveTo(18.4f, 5.6f); lineTo(14.8f, 9.2f)
                moveTo(9.2f, 14.8f); lineTo(5.6f, 18.4f)
            }
        }
    }

    val Shield: ImageVector by lazy {
        strokeIcon("Shield") {
            line {
                moveTo(12f, 3f); lineTo(20f, 6f); lineTo(20f, 12f)
                curveTo(20f, 17f, 16.5f, 20f, 12f, 21f)
                curveTo(7.5f, 20f, 4f, 17f, 4f, 12f)
                lineTo(4f, 6f); close()
                moveTo(9f, 12f); lineTo(11f, 14f); lineTo(15f, 10f)
            }
        }
    }

    val Lab: ImageVector by lazy {
        strokeIcon("Lab") {
            line {
                moveTo(3f, 3f); lineTo(3f, 21f); lineTo(21f, 21f)
                moveTo(7f, 15f); lineTo(11f, 10f); lineTo(14f, 13f); lineTo(19f, 6f)
            }
        }
    }

    val Battery: ImageVector by lazy {
        strokeIcon("Battery") {
            line {
                moveTo(3f, 8f); lineTo(18f, 8f); lineTo(18f, 16f); lineTo(3f, 16f); close()
                moveTo(20.5f, 10.5f); lineTo(20.5f, 13.5f)
                moveTo(7f, 10.5f); lineTo(7f, 13.5f)
                moveTo(11f, 10.5f); lineTo(11f, 13.5f)
            }
        }
    }

    val Palette: ImageVector by lazy {
        strokeIcon("Palette") {
            line {
                moveTo(12f, 3f); arcTo(9f, 9f, 0f, true, false, 12f, 21f)
                arcTo(2.5f, 2.5f, 0f, false, false, 14.5f, 18.5f)
                curveTo(14.5f, 17.8f, 14.2f, 17.2f, 13.8f, 16.8f)
                curveTo(13.4f, 16.4f, 13.2f, 15.9f, 13.2f, 15.3f)
                arcTo(2.3f, 2.3f, 0f, false, true, 15.5f, 13f)
                lineTo(17.5f, 13f)
                arcTo(3.5f, 3.5f, 0f, false, false, 21f, 9.5f)
                curveTo(21f, 5.8f, 17f, 3f, 12f, 3f); close()
            }
        }
    }

    val Link: ImageVector by lazy {
        strokeIcon("Link") {
            line {
                moveTo(10f, 14f); arcTo(4f, 4f, 0f, false, false, 15.7f, 14f); lineTo(18.7f, 11f)
                arcTo(4f, 4f, 0f, false, false, 13f, 5.3f); lineTo(12f, 6.3f)
                moveTo(14f, 10f); arcTo(4f, 4f, 0f, false, false, 8.3f, 10f); lineTo(5.3f, 13f)
                arcTo(4f, 4f, 0f, false, false, 11f, 18.7f); lineTo(12f, 17.7f)
            }
        }
    }

    val Wifi: ImageVector by lazy {
        strokeIcon("Wifi") {
            line {
                moveTo(2.5f, 9.5f); arcTo(14f, 14f, 0f, false, true, 21.5f, 9.5f)
                moveTo(5.5f, 12.8f); arcTo(9.5f, 9.5f, 0f, false, true, 18.5f, 12.8f)
                moveTo(8.8f, 16.2f); arcTo(4.8f, 4.8f, 0f, false, true, 15.2f, 16.2f)
                moveTo(12f, 19.5f); lineTo(12f, 19.6f)
            }
        }
    }

    val Flask: ImageVector by lazy {
        strokeIcon("Flask") {
            line {
                moveTo(9f, 3f); lineTo(15f, 3f)
                moveTo(10f, 3f); lineTo(10f, 9f); lineTo(4.8f, 18.3f)
                arcTo(1.7f, 1.7f, 0f, false, false, 6.3f, 20.8f); lineTo(17.7f, 20.8f)
                arcTo(1.7f, 1.7f, 0f, false, false, 19.2f, 18.3f); lineTo(14f, 9f); lineTo(14f, 3f)
                moveTo(7.5f, 15f); lineTo(16.5f, 15f)
            }
        }
    }

    val Retry: ImageVector by lazy {
        strokeIcon("Retry") {
            line {
                moveTo(4f, 12f); arcTo(8f, 8f, 0f, false, true, 18f, 6.7f); lineTo(20f, 9f)
                moveTo(20f, 4f); lineTo(20f, 9f); lineTo(15f, 9f)
                moveTo(20f, 12f); arcTo(8f, 8f, 0f, false, true, 6f, 17.3f); lineTo(4f, 15f)
                moveTo(4f, 20f); lineTo(4f, 15f); lineTo(9f, 15f)
            }
        }
    }

    val Bell: ImageVector by lazy {
        strokeIcon("Bell") {
            line {
                moveTo(6f, 16f); lineTo(6f, 11f); arcTo(6f, 6f, 0f, false, true, 18f, 11f); lineTo(18f, 16f)
                lineTo(20f, 18f); lineTo(4f, 18f); close()
                moveTo(10f, 21f); lineTo(14f, 21f)
            }
        }
    }

    val Chip: ImageVector by lazy {
        strokeIcon("Chip") {
            line {
                moveTo(7f, 7f); lineTo(17f, 7f); lineTo(17f, 17f); lineTo(7f, 17f); close()
                moveTo(10f, 10f); lineTo(14f, 10f); lineTo(14f, 14f); lineTo(10f, 14f); close()
                moveTo(9f, 3f); lineTo(9f, 7f); moveTo(15f, 3f); lineTo(15f, 7f)
                moveTo(9f, 17f); lineTo(9f, 21f); moveTo(15f, 17f); lineTo(15f, 21f)
                moveTo(3f, 9f); lineTo(7f, 9f); moveTo(3f, 15f); lineTo(7f, 15f)
                moveTo(17f, 9f); lineTo(21f, 9f); moveTo(17f, 15f); lineTo(21f, 15f)
            }
        }
    }

    val Trash: ImageVector by lazy {
        strokeIcon("Trash") {
            line {
                moveTo(4f, 7f); lineTo(20f, 7f)
                moveTo(9f, 7f); lineTo(9f, 4f); lineTo(15f, 4f); lineTo(15f, 7f)
                moveTo(6f, 7f); lineTo(7f, 21f); lineTo(17f, 21f); lineTo(18f, 7f)
            }
        }
    }

    val Close: ImageVector by lazy {
        strokeIcon("Close") { line { moveTo(6f, 6f); lineTo(18f, 18f); moveTo(18f, 6f); lineTo(6f, 18f) } }
    }

    val Swap: ImageVector by lazy {
        strokeIcon("Swap") {
            line {
                moveTo(7f, 7f); lineTo(19f, 7f); moveTo(15f, 3f); lineTo(19f, 7f); lineTo(15f, 11f)
                moveTo(17f, 17f); lineTo(5f, 17f); moveTo(9f, 13f); lineTo(5f, 17f); lineTo(9f, 21f)
            }
        }
    }

    val Audio: ImageVector by lazy {
        strokeIcon("Audio") {
            line {
                moveTo(4f, 9f); lineTo(4f, 15f); lineTo(8f, 15f); lineTo(13f, 19f); lineTo(13f, 5f); lineTo(8f, 9f); close()
                moveTo(16f, 9f); arcTo(4f, 4f, 0f, false, true, 16f, 15f)
                moveTo(19f, 6f); arcTo(8f, 8f, 0f, false, true, 19f, 18f)
            }
        }
    }

    val Share: ImageVector by lazy {
        strokeIcon("Share") {
            line {
                moveTo(12f, 15f); lineTo(12f, 4f); moveTo(7.5f, 8.5f); lineTo(12f, 4f); lineTo(16.5f, 8.5f)
                moveTo(4f, 16f); lineTo(4f, 19f); lineTo(20f, 19f); lineTo(20f, 16f)
            }
        }
    }

    val AirwavesOutlined: ImageVector by lazy {
        strokeIcon("AirwavesOutlined") {
            line {
                moveTo(12f, 12f); arcTo(1.5f, 1.5f, 0f, true, false, 12f, 12.01f)
                moveTo(8.5f, 8.5f); arcTo(5f, 5f, 0f, false, false, 8.5f, 15.5f)
                moveTo(15.5f, 8.5f); arcTo(5f, 5f, 0f, false, true, 15.5f, 15.5f)
                moveTo(5.6f, 5.6f); arcTo(9f, 9f, 0f, false, false, 5.6f, 18.4f)
                moveTo(18.4f, 5.6f); arcTo(9f, 9f, 0f, false, true, 18.4f, 18.4f)
            }
        }
    }

    val AirwavesFilled: ImageVector by lazy {
        strokeIcon("AirwavesFilled") {
            filled {
                moveTo(12f, 9.5f); arcTo(2.5f, 2.5f, 0f, true, false, 12f, 14.5f); arcTo(2.5f, 2.5f, 0f, true, false, 12f, 9.5f); close()
            }
            line {
                moveTo(8.2f, 8.2f); arcTo(5.4f, 5.4f, 0f, false, false, 8.2f, 15.8f)
                moveTo(15.8f, 8.2f); arcTo(5.4f, 5.4f, 0f, false, true, 15.8f, 15.8f)
                moveTo(5.2f, 5.2f); arcTo(9.6f, 9.6f, 0f, false, false, 5.2f, 18.8f)
                moveTo(18.8f, 5.2f); arcTo(9.6f, 9.6f, 0f, false, true, 18.8f, 18.8f)
            }
        }
    }

    val QrCode: ImageVector by lazy {
        strokeIcon("QrCode") {
            line {
                moveTo(4f, 4f); lineTo(10f, 4f); lineTo(10f, 10f); lineTo(4f, 10f); close()
                moveTo(14f, 4f); lineTo(20f, 4f); lineTo(20f, 10f); lineTo(14f, 10f); close()
                moveTo(4f, 14f); lineTo(10f, 14f); lineTo(10f, 20f); lineTo(4f, 20f); close()
                moveTo(14f, 14f); lineTo(16f, 14f); moveTo(18f, 14f); lineTo(20f, 14f); lineTo(20f, 16f)
                moveTo(14f, 18f); lineTo(14f, 20f); lineTo(20f, 20f)
            }
        }
    }

    val Flashlight: ImageVector by lazy {
        strokeIcon("Flashlight") {
            line {
                moveTo(8f, 3f); lineTo(16f, 3f); lineTo(16f, 7f); lineTo(14f, 10f); lineTo(14f, 21f)
                lineTo(10f, 21f); lineTo(10f, 10f); lineTo(8f, 7f); close()
                moveTo(12f, 13f); lineTo(12f, 15f)
            }
        }
    }

    val Reply: ImageVector by lazy {
        strokeIcon("Reply", autoMirror = true) {
            line {
                moveTo(9f, 8f); lineTo(4f, 12f); lineTo(9f, 16f)
                moveTo(4f, 12f); lineTo(14.5f, 12f); arcTo(5.5f, 5.5f, 0f, false, true, 20f, 17.5f); lineTo(20f, 19f)
            }
        }
    }

    val CheckIn: ImageVector by lazy {
        strokeIcon("CheckIn") {
            line {
                moveTo(5f, 4f); lineTo(19f, 4f); arcTo(2f, 2f, 0f, false, true, 21f, 6f)
                lineTo(21f, 18f); arcTo(2f, 2f, 0f, false, true, 19f, 20f)
                lineTo(5f, 20f); arcTo(2f, 2f, 0f, false, true, 3f, 18f)
                lineTo(3f, 6f); arcTo(2f, 2f, 0f, false, true, 5f, 4f)
                moveTo(8f, 12f); lineTo(11f, 15f); lineTo(16.5f, 9.5f)
            }
        }
    }

    val Bookmark: ImageVector by lazy {
        strokeIcon("Bookmark") {
            line {
                moveTo(6f, 4f); lineTo(18f, 4f); lineTo(18f, 20f); lineTo(12f, 16f); lineTo(6f, 20f); close()
            }
        }
    }

    val Play: ImageVector by lazy {
        strokeIcon("Play") {
            filled { moveTo(7.5f, 5.5f); lineTo(19f, 12f); lineTo(7.5f, 18.5f); close() }
        }
    }

    val Stop: ImageVector by lazy {
        strokeIcon("Stop") {
            filled { moveTo(6.5f, 6.5f); lineTo(17.5f, 6.5f); lineTo(17.5f, 17.5f); lineTo(6.5f, 17.5f); close() }
        }
    }

    val Plus: ImageVector by lazy {
        strokeIcon("Plus") {
            line { moveTo(12f, 5f); lineTo(12f, 19f); moveTo(5f, 12f); lineTo(19f, 12f) }
        }
    }

    val VolumeUp: ImageVector by lazy {
        strokeIcon("VolumeUp") {
            line {
                moveTo(3f, 9f); lineTo(3f, 15f); lineTo(7.5f, 15f); lineTo(13f, 19.5f); lineTo(13f, 4.5f); lineTo(7.5f, 9f); close()
                moveTo(16.5f, 8.8f); arcTo(4.5f, 4.5f, 0f, false, true, 16.5f, 15.2f)
                moveTo(19.5f, 6f); arcTo(8.5f, 8.5f, 0f, false, true, 19.5f, 18f)
            }
        }
    }

    val MedKit: ImageVector by lazy {
        strokeIcon("MedKit") {
            line {
                moveTo(4f, 8f); lineTo(20f, 8f); lineTo(20f, 20f); lineTo(4f, 20f); close()
                moveTo(9f, 8f); lineTo(9f, 5f); lineTo(15f, 5f); lineTo(15f, 8f)
                moveTo(12f, 11f); lineTo(12f, 17f)
                moveTo(9f, 14f); lineTo(15f, 14f)
            }
        }
    }

    val Poll: ImageVector by lazy {
        strokeIcon("Poll") {
            line {
                moveTo(4f, 4f); lineTo(20f, 4f); lineTo(20f, 20f); lineTo(4f, 20f); close()
                moveTo(8f, 16f); lineTo(8f, 12f)
                moveTo(12f, 16f); lineTo(12f, 8f)
                moveTo(16f, 16f); lineTo(16f, 10.5f)
            }
        }
    }

    val Terminal: ImageVector by lazy {
        strokeIcon("Terminal") {
            line {
                moveTo(3f, 5f); lineTo(21f, 5f); lineTo(21f, 19f); lineTo(3f, 19f); close()
                moveTo(7f, 9.5f); lineTo(10f, 12f); lineTo(7f, 14.5f)
                moveTo(12f, 14.5f); lineTo(17f, 14.5f)
            }
        }
    }

    val Sun: ImageVector by lazy {
        strokeIcon("Sun") {
            line {
                moveTo(12f, 8f); arcTo(4f, 4f, 0f, true, false, 12f, 16f); arcTo(4f, 4f, 0f, true, false, 12f, 8f)
                moveTo(12f, 2.5f); lineTo(12f, 5f)
                moveTo(12f, 19f); lineTo(12f, 21.5f)
                moveTo(2.5f, 12f); lineTo(5f, 12f)
                moveTo(19f, 12f); lineTo(21.5f, 12f)
                moveTo(5.3f, 5.3f); lineTo(7.1f, 7.1f)
                moveTo(16.9f, 16.9f); lineTo(18.7f, 18.7f)
                moveTo(18.7f, 5.3f); lineTo(16.9f, 7.1f)
                moveTo(7.1f, 16.9f); lineTo(5.3f, 18.7f)
            }
        }
    }

    val Route: ImageVector by lazy {
        strokeIcon("Route") {
            line {
                moveTo(6f, 17f); arcTo(2f, 2f, 0f, true, false, 6f, 21f); arcTo(2f, 2f, 0f, true, false, 6f, 17f)
                moveTo(18f, 3f); arcTo(2f, 2f, 0f, true, false, 18f, 7f); arcTo(2f, 2f, 0f, true, false, 18f, 3f)
                moveTo(8f, 19f); lineTo(14f, 19f); arcTo(3f, 3f, 0f, false, false, 14f, 13f)
                lineTo(10f, 13f); arcTo(3f, 3f, 0f, false, true, 10f, 7f); lineTo(16f, 7f)
            }
        }
    }

    val Siren: ImageVector by lazy {
        strokeIcon("Siren") {
            line {
                moveTo(5f, 19f); lineTo(19f, 19f)
                moveTo(7f, 19f); lineTo(8f, 11f); arcTo(4f, 4f, 0f, false, true, 16f, 11f); lineTo(17f, 19f)
                moveTo(12f, 3f); lineTo(12f, 5f)
                moveTo(5.5f, 6.5f); lineTo(7f, 8f)
                moveTo(18.5f, 6.5f); lineTo(17f, 8f)
            }
        }
    }

    val Dialpad: ImageVector by lazy {
        strokeIcon("Dialpad") {
            line {
                moveTo(6f, 5f); lineTo(6.1f, 5f); moveTo(12f, 5f); lineTo(12.1f, 5f); moveTo(18f, 5f); lineTo(18.1f, 5f)
                moveTo(6f, 10f); lineTo(6.1f, 10f); moveTo(12f, 10f); lineTo(12.1f, 10f); moveTo(18f, 10f); lineTo(18.1f, 10f)
                moveTo(6f, 15f); lineTo(6.1f, 15f); moveTo(12f, 15f); lineTo(12.1f, 15f); moveTo(18f, 15f); lineTo(18.1f, 15f)
                moveTo(12f, 20f); lineTo(12.1f, 20f)
            }
        }
    }

    val Copy: ImageVector by lazy {
        strokeIcon("Copy") {
            line {
                moveTo(9f, 9f); lineTo(20f, 9f); lineTo(20f, 20f); lineTo(9f, 20f); close()
                moveTo(15f, 9f); lineTo(15f, 4f); lineTo(4f, 4f); lineTo(4f, 15f); lineTo(9f, 15f)
            }
        }
    }

    val Forward: ImageVector by lazy {
        strokeIcon("Forward", autoMirror = true) {
            line {
                moveTo(15f, 8f); lineTo(20f, 12f); lineTo(15f, 16f)
                moveTo(20f, 12f); lineTo(9.5f, 12f); arcTo(5.5f, 5.5f, 0f, false, false, 4f, 17.5f); lineTo(4f, 19f)
            }
        }
    }

    val Undo: ImageVector by lazy {
        strokeIcon("Undo", autoMirror = true) {
            line {
                moveTo(9f, 7f); lineTo(4f, 11f); lineTo(9f, 15f)
                moveTo(4f, 11f); lineTo(14.5f, 11f); arcTo(5.5f, 5.5f, 0f, false, true, 14.5f, 21f); lineTo(11f, 21f)
            }
        }
    }

    val FileDoc: ImageVector by lazy {
        strokeIcon("FileDoc") {
            line {
                moveTo(6f, 3f); lineTo(14f, 3f); lineTo(19f, 8f); lineTo(19f, 21f); lineTo(6f, 21f); close()
                moveTo(14f, 3f); lineTo(14f, 8f); lineTo(19f, 8f)
                moveTo(9f, 13f); lineTo(16f, 13f)
                moveTo(9f, 17f); lineTo(14f, 17f)
            }
        }
    }

    val Weather: ImageVector by lazy {
        strokeIcon("Weather") {
            line {
                moveTo(7f, 18f); lineTo(17.5f, 18f)
                arcTo(3.5f, 3.5f, 0f, false, false, 18f, 11.1f)
                arcTo(5.5f, 5.5f, 0f, false, false, 7.4f, 9.5f)
                arcTo(4f, 4f, 0f, false, false, 7f, 18f); close()
            }
        }
    }

    /** 24dp Cyber-Link handheld radio glyph. */
    val DeviceRadio: ImageVector by lazy {
        strokeIcon("DeviceRadio") {
            line {
                // Rounded body (5,8)-(19,21) r=2
                moveTo(7f, 8f); lineTo(17f, 8f)
                arcTo(2f, 2f, 0f, false, true, 19f, 10f)
                lineTo(19f, 19f)
                arcTo(2f, 2f, 0f, false, true, 17f, 21f)
                lineTo(7f, 21f)
                arcTo(2f, 2f, 0f, false, true, 5f, 19f)
                lineTo(5f, 10f)
                arcTo(2f, 2f, 0f, false, true, 7f, 8f); close()
                // Antenna (8,8) -> (8,3)
                moveTo(8f, 8f); lineTo(8f, 3f)
                // Horizontal divider (5,15) -> (19,15)
                moveTo(5f, 15f); lineTo(19f, 15f)
                // Speaker grill ticks at x=9, 12, 15
                moveTo(9f, 17.5f); lineTo(9f, 18.5f)
                moveTo(12f, 17.5f); lineTo(12f, 18.5f)
                moveTo(15f, 17.5f); lineTo(15f, 18.5f)
            }
            filled {
                // Indicator LED dot at (15, 11.5) r=1.5
                moveTo(15f, 10f)
                arcTo(1.5f, 1.5f, 0f, true, false, 15f, 13f)
                arcTo(1.5f, 1.5f, 0f, true, false, 15f, 10f); close()
            }
        }
    }

    val Emoji: ImageVector by lazy {
        strokeIcon("Emoji") {
            line {
                moveTo(12f, 3f); arcTo(9f, 9f, 0f, true, false, 12f, 21f); arcTo(9f, 9f, 0f, true, false, 12f, 3f)
                moveTo(9f, 10f); lineTo(9.1f, 10f)
                moveTo(15f, 10f); lineTo(15.1f, 10f)
                moveTo(8.5f, 14.2f); curveTo(9.5f, 16.2f, 14.5f, 16.2f, 15.5f, 14.2f)
            }
        }
    }

    val Wallpaper: ImageVector by lazy {
        strokeIcon("Wallpaper") {
            line {
                moveTo(4f, 5f); lineTo(20f, 5f); lineTo(20f, 19f); lineTo(4f, 19f); close()
                moveTo(8.5f, 9.5f); arcTo(1.5f, 1.5f, 0f, true, false, 8.5f, 12.5f); arcTo(1.5f, 1.5f, 0f, true, false, 8.5f, 9.5f)
                moveTo(5f, 17f); lineTo(10f, 13f); lineTo(13.5f, 16f); lineTo(16.5f, 12.5f); lineTo(19.5f, 17f)
            }
        }
    }

    val Person: ImageVector by lazy {
        strokeIcon("Person") {
            line {
                moveTo(12f, 5f); arcTo(3.5f, 3.5f, 0f, true, false, 12f, 12f); arcTo(3.5f, 3.5f, 0f, true, false, 12f, 5f)
                moveTo(5f, 20f); curveTo(5f, 16.2f, 8.1f, 14.5f, 12f, 14.5f); curveTo(15.9f, 14.5f, 19f, 16.2f, 19f, 20f)
            }
        }
    }

    val Contacts: ImageVector by lazy {
        strokeIcon("Contacts") {
            line {
                moveTo(5f, 4f); lineTo(19f, 4f); lineTo(19f, 20f); lineTo(5f, 20f); close()
                moveTo(3f, 8f); lineTo(5f, 8f); moveTo(3f, 12f); lineTo(5f, 12f); moveTo(3f, 16f); lineTo(5f, 16f)
                moveTo(12f, 8f); arcTo(2f, 2f, 0f, true, false, 12f, 12f); arcTo(2f, 2f, 0f, true, false, 12f, 8f)
                moveTo(8.5f, 16.5f); curveTo(8.8f, 14.5f, 10.3f, 13.8f, 12f, 13.8f); curveTo(13.7f, 13.8f, 15.2f, 14.5f, 15.5f, 16.5f)
            }
        }
    }

    val Info: ImageVector by lazy {
        strokeIcon("Info") {
            line {
                moveTo(12f, 3f); arcTo(9f, 9f, 0f, true, false, 12f, 21f); arcTo(9f, 9f, 0f, true, false, 12f, 3f)
                moveTo(12f, 8.2f); lineTo(12f, 8.3f)
                moveTo(12f, 11.5f); lineTo(12f, 16.5f)
            }
        }
    }

    val Block: ImageVector by lazy {
        strokeIcon("Block") {
            line {
                moveTo(12f, 3f); arcTo(9f, 9f, 0f, true, false, 12f, 21f); arcTo(9f, 9f, 0f, true, false, 12f, 3f)
                moveTo(6.2f, 6.2f); lineTo(17.8f, 17.8f)
            }
        }
    }
}
