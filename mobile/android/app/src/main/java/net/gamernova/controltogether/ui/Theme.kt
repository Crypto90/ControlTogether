// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
package net.gamernova.controltogether.ui

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.sp
import net.gamernova.controltogether.R

/** The desktop app's colours (gui/src/qml/controls/Theme.qml). */
object Ct {
    val ground = Color(0xFF0C0A1D)
    val card = Color(0xFF15122B)
    val cardHigh = Color(0xFF1A1535)
    val raised = Color(0xFF1D1938)
    val field = Color(0xFF0F0C22)
    val popup = Color(0xFF1B1735)
    val line = Color(0x14FFFFFF)
    val lineStrong = Color(0x24FFFFFF)
    val brandFrom = Color(0xFF8C52FF)
    val brandTo = Color(0xFFF0469B)
    val nameFrom = Color(0xFFA77BFF)
    val nameTo = Color(0xFF00F2FF)
    val buttonFrom = Color(0xFF7A3CF5)
    val buttonTo = Color(0xFFC92D7B)
    val heading = Color(0xFF7C86FF)
    val headingSoft = Color(0xFFA9B0FF)
    val focus = Color(0xFF00F2FF)
    val good = Color(0xFF34D399)
    val wait = Color(0xFFF5B942)
    val bad = Color(0xFFF0466E)
    val text = Color(0xFFF3F1FF)
    val textSoft = Color(0xFFB9B4D6)
    val textDim = Color(0xFF8F8AAD)

    val nameGradient get() = Brush.horizontalGradient(listOf(nameFrom, nameTo))
    val buttonGradient get() = Brush.horizontalGradient(listOf(buttonFrom, buttonTo))
}

val Jakarta = FontFamily(
    Font(R.font.plus_jakarta_sans, FontWeight.Normal),
    Font(R.font.plus_jakarta_sans, FontWeight.Medium),
    Font(R.font.plus_jakarta_sans, FontWeight.SemiBold),
    Font(R.font.plus_jakarta_sans, FontWeight.Bold),
    Font(R.font.plus_jakarta_sans, FontWeight.ExtraBold),
)

@Composable
fun CtTheme(content: @Composable () -> Unit) {
    val base = TextStyle(fontFamily = Jakarta, color = Ct.text)
    MaterialTheme(
        colorScheme = darkColorScheme(
            primary = Ct.buttonFrom,
            onPrimary = Color.White,
            secondary = Ct.focus,
            background = Ct.ground,
            onBackground = Ct.text,
            surface = Ct.card,
            onSurface = Ct.text,
            surfaceVariant = Ct.cardHigh,
            onSurfaceVariant = Ct.textSoft,
            outline = Ct.lineStrong,
            error = Ct.bad,
        ),
        typography = Typography(
            displaySmall = base.copy(fontWeight = FontWeight.ExtraBold, fontSize = 34.sp, letterSpacing = (-0.6).sp),
            headlineSmall = base.copy(fontWeight = FontWeight.Bold, fontSize = 22.sp),
            titleMedium = base.copy(fontWeight = FontWeight.Bold, fontSize = 17.sp),
            titleSmall = base.copy(fontWeight = FontWeight.SemiBold, fontSize = 14.sp),
            bodyLarge = base.copy(fontSize = 16.sp, lineHeight = 23.sp),
            bodyMedium = base.copy(fontSize = 14.sp, lineHeight = 20.sp, color = Ct.textSoft),
            bodySmall = base.copy(fontSize = 12.sp, lineHeight = 16.sp, color = Ct.textDim),
            labelLarge = base.copy(fontWeight = FontWeight.Bold, fontSize = 15.sp),
            labelMedium = base.copy(fontWeight = FontWeight.SemiBold, fontSize = 12.sp, letterSpacing = 0.6.sp),
        ),
        content = content,
    )
}
