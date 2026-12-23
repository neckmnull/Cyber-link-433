package com.cyberlink.app.ui.screens

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberModalBottomSheetState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.cyberlink.app.R
import com.cyberlink.app.core.HumanCopy
import com.cyberlink.app.ui.CyberLinkViewModel
import com.cyberlink.app.ui.RadioUiState
import com.cyberlink.app.ui.theme.AutoLockTimeout
import com.cyberlink.app.ui.theme.ConcentricCard
import com.cyberlink.app.ui.theme.CyberLinkIcons
import com.cyberlink.app.ui.theme.ExpressiveButtonSize
import com.cyberlink.app.ui.theme.ExpressiveConnectedGroup
import com.cyberlink.app.ui.theme.ExpressiveCorner
import com.cyberlink.app.ui.theme.ExpressiveMorphButton
import com.cyberlink.app.ui.theme.PeerAvatar
import com.cyberlink.app.ui.theme.emphasized
import com.cyberlink.app.ui.theme.tabular
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.io.FileOutputStream
import kotlin.math.max

// ==================== 1. Chat Wallpaper Model & Catalog ====================

enum class WallpaperKind(val key: String) {
    Topo("topo"),
    Solid("solid"),
    Gradient("gradient"),
    Pattern("pattern"),
    Photo("photo");

    companion object {
        fun fromKey(k: String?): WallpaperKind = entries.firstOrNull { it.key == k } ?: Topo
    }
}

data class ChatWallpaperSpec(
    val id: String,
    val kind: WallpaperKind,
    val colors: List<Long> = emptyList(),
    val pattern: String = "",
    val photoPath: String? = null,
) {
    fun encode(): String {
        if (kind == WallpaperKind.Topo && id == "topo") return "topo"
        return JSONObject().apply {
            put("id", id)
            put("kind", kind.key)
            val arr = JSONArray()
            colors.forEach { arr.put(it) }
            put("colors", arr)
            if (pattern.isNotEmpty()) put("pattern", pattern)
            if (!photoPath.isNullOrBlank()) put("photoPath", photoPath)
        }.toString()
    }

    companion object {
        val DefaultTopo = ChatWallpaperSpec(id = "topo", kind = WallpaperKind.Topo)

        fun decode(raw: String?): ChatWallpaperSpec {
            if (raw.isNullOrBlank() || raw == "topo") return DefaultTopo
            // Fast lookup for preset IDs
            WallpaperCatalog.byId(raw)?.let { return it }
            return runCatching {
                val obj = JSONObject(raw)
                val id = obj.optString("id", "topo")
                val kind = WallpaperKind.fromKey(obj.optString("kind", "topo"))
                val arr = obj.optJSONArray("colors")
                val cols = buildList {
                    if (arr != null) {
                        for (i in 0 until arr.length()) add(arr.optLong(i))
                    }
                }
                val pattern = obj.optString("pattern", "")
                val photo = obj.optString("photoPath", "").ifBlank { null }
                ChatWallpaperSpec(id = id, kind = kind, colors = cols, pattern = pattern, photoPath = photo)
            }.getOrElse { DefaultTopo }
        }
    }
}

data class WallpaperOption(val title: String, val spec: ChatWallpaperSpec)

object WallpaperCatalog {
    val topoOption = WallpaperOption("Контуры Сириуса", ChatWallpaperSpec.DefaultTopo)

    val solidOptions: List<WallpaperOption> = listOf(
        WallpaperOption("Лаванда", ChatWallpaperSpec("solid-lavender", WallpaperKind.Solid, listOf(0xFFE9DDF7))),
        WallpaperOption("Голубой", ChatWallpaperSpec("solid-blue", WallpaperKind.Solid, listOf(0xFFDCEEFF))),
        WallpaperOption("Кремовый", ChatWallpaperSpec("solid-cream", WallpaperKind.Solid, listOf(0xFFFFF1D9))),
        WallpaperOption("Розовый", ChatWallpaperSpec("solid-pink", WallpaperKind.Solid, listOf(0xFFFFE1EA))),
        WallpaperOption("Мята", ChatWallpaperSpec("solid-mint", WallpaperKind.Solid, listOf(0xFFD9F3E8))),
        WallpaperOption("Фиолетовый", ChatWallpaperSpec("solid-violet", WallpaperKind.Solid, listOf(0xFF37264B))),
        WallpaperOption("Тёмно-синий", ChatWallpaperSpec("solid-navy", WallpaperKind.Solid, listOf(0xFF18283F))),
        WallpaperOption("Графит", ChatWallpaperSpec("solid-charcoal", WallpaperKind.Solid, listOf(0xFF282A30))),
    )

    val gradientOptions: List<WallpaperOption> = listOf(
        WallpaperOption("Лаванда и розовый", ChatWallpaperSpec("gradient-lavender", WallpaperKind.Gradient, listOf(0xFFD7C4F4, 0xFFFFD3E5))),
        WallpaperOption("Синий и фиолетовый", ChatWallpaperSpec("gradient-blue", WallpaperKind.Gradient, listOf(0xFF9CD9F2, 0xFFC9B5F1))),
        WallpaperOption("Персик и коралл", ChatWallpaperSpec("gradient-peach", WallpaperKind.Gradient, listOf(0xFFFFD7AF, 0xFFFFAAA4))),
        WallpaperOption("Мята и бирюза", ChatWallpaperSpec("gradient-mint", WallpaperKind.Gradient, listOf(0xFFBDEEDC, 0xFF8FD9D5))),
        WallpaperOption("Фиолетовый и ночь", ChatWallpaperSpec("gradient-night", WallpaperKind.Gradient, listOf(0xFF39215B, 0xFF11131D))),
        WallpaperOption("Закат", ChatWallpaperSpec("gradient-sunset", WallpaperKind.Gradient, listOf(0xFFFF9E54, 0xFFE84D8A))),
    )

    val patternOptions: List<WallpaperOption> = listOf(
        WallpaperOption("Точки", ChatWallpaperSpec("pattern-dots", WallpaperKind.Pattern, listOf(0xFFE8DCF6), pattern = "dots")),
        WallpaperOption("Геометрия", ChatWallpaperSpec("pattern-geometry", WallpaperKind.Pattern, listOf(0xFFDCEEFF), pattern = "geometry")),
        WallpaperOption("Волны", ChatWallpaperSpec("pattern-waves", WallpaperKind.Pattern, listOf(0xFFFFE7D2), pattern = "waves")),
    )

    val allBuiltInOptions: List<WallpaperOption> =
        listOf(topoOption) + solidOptions + gradientOptions + patternOptions

    fun byId(id: String): ChatWallpaperSpec? = allBuiltInOptions.firstOrNull { it.spec.id == id }?.spec

    fun titleFor(spec: ChatWallpaperSpec): String {
        if (spec.kind == WallpaperKind.Photo) return "Своя фотография"
        return allBuiltInOptions.firstOrNull { it.spec.id == spec.id }?.title ?: "Контуры Сириуса"
    }

    fun resolveForChannel(
        defaultRaw: String,
        channelWallpapersJson: String,
        channelKey: String?,
    ): ChatWallpaperSpec {
        if (!channelKey.isNullOrBlank()) {
            val override = runCatching {
                val obj = JSONObject(channelWallpapersJson.ifBlank { "{}" })
                if (obj.has(channelKey)) obj.optString(channelKey, "").ifBlank { null } else null
            }.getOrNull()
            if (override != null) return ChatWallpaperSpec.decode(override)
        }
        return ChatWallpaperSpec.decode(defaultRaw)
    }

    fun withChannelOverride(
        channelWallpapersJson: String,
        channelKey: String,
        spec: ChatWallpaperSpec?,
    ): String {
        val obj = runCatching { JSONObject(channelWallpapersJson.ifBlank { "{}" }) }.getOrElse { JSONObject() }
        if (spec == null) {
            obj.remove(channelKey)
        } else {
            obj.put(channelKey, spec.encode())
        }
        return obj.toString()
    }
}

// ==================== 2. 6-Category Russian Emoji Catalog ====================

data class EmojiCategory(val title: String, val emojis: List<String>)

object EmojiCatalog {
    val defaultRecents: List<String> = listOf("😀", "😂", "😊", "❤️", "👍", "🙏", "✨", "🔥")

    val categories: List<EmojiCategory> = listOf(
        EmojiCategory(
            "Смайлы",
            listOf(
                "😀", "😃", "😄", "😁", "😆", "😅", "😂", "🤣",
                "🥲", "😊", "😇", "🙂", "🙃", "😉", "😍", "🥰",
                "😘", "😋", "😛", "🤗", "🤔", "🤭", "😎", "🥳",
                "😭", "😢", "😡", "😴", "🤩", "🥹", "😌", "🤝",
            ),
        ),
        EmojiCategory(
            "Жесты",
            listOf(
                "👋", "🤚", "🖐️", "✋", "👌", "🤌", "🤏", "✌️",
                "🤞", "🫰", "🤟", "🤘", "🤙", "👈", "👉", "👇",
                "👍", "👎", "✊", "👊", "👏", "🙌", "👐", "🤲",
                "🙏", "💪", "🫶", "❤️", "💔", "💯", "✨", "🔥",
            ),
        ),
        EmojiCategory(
            "Природа",
            listOf(
                "🐶", "🐱", "🐭", "🐹", "🐰", "🦊", "🐻", "🐼",
                "🐨", "🐯", "🦁", "🐸", "🐵", "🐧", "🐦", "🦋",
                "🌷", "🌹", "🌻", "🌼", "🌈", "☀️", "🌙", "⭐",
                "🌟", "☁️", "❄️", "🍀", "🌿", "🌊", "🌸", "🌺",
            ),
        ),
        EmojiCategory(
            "Еда",
            listOf(
                "🍏", "🍎", "🍐", "🍊", "🍋", "🍌", "🍉", "🍇",
                "🍓", "🫐", "🍒", "🍑", "🥭", "🍍", "🥥", "🥝",
                "🍅", "🥑", "🥕", "🌽", "🍕", "🍔", "🍟", "🌮",
                "🍜", "🍣", "🍰", "🍩", "🍪", "🍫", "☕", "🧋",
            ),
        ),
        EmojiCategory(
            "Путешествия",
            listOf(
                "🚗", "🚕", "🚌", "🚎", "🏎️", "🚲", "🛵", "🚆",
                "✈️", "🚀", "🚁", "⛵", "🚢", "🏖️", "🏔️", "🌋",
                "🏠", "🏰", "🗽", "🌆", "🌃", "🌉", "🎡", "🎢",
                "🗺️", "🧭", "🎒", "🧳", "🏕️", "🛣️", "🌍", "🛫",
            ),
        ),
        EmojiCategory(
            "Символы",
            listOf(
                "🎉", "🎊", "🎁", "🎈", "🎂", "🎵", "🎶", "🎤",
                "🎧", "🎮", "🎨", "⚽", "🏀", "🏆", "🥇", "💎",
                "💡", "📱", "💻", "📷", "📚", "✉️", "🔔", "✅",
                "❌", "❓", "❗", "➕", "❤️", "💛", "💚", "💙",
            ),
        ),
    )

    fun parseRecent(csv: String?): List<String> {
        val list = csv.orEmpty().split(",").map { it.trim() }.filter { it.isNotEmpty() }.distinct()
        return if (list.isEmpty()) defaultRecents else list
    }

    fun recordRecent(csv: String?, emoji: String, maxItems: Int = 16): String {
        val clean = emoji.trim()
        if (clean.isEmpty()) return csv.orEmpty()
        val updated = (listOf(clean) + parseRecent(csv)).distinct().take(maxItems)
        return updated.joinToString(",")
    }
}

// ==================== 3. Local User Profile & Contacts Book Models ====================

data class UserProfileData(
    val nickname: String,
    val username: String,
    val bio: String,
    val avatarPath: String = "",
    val publicId: String = "",
) {
    val initials: String
        get() = nickname.trim().split(Regex("\\s+"))
            .filter { it.isNotEmpty() }
            .take(2)
            .joinToString("") { it.first().uppercase() }
            .ifEmpty { "С" }

    companion object {
        fun sanitize(
            nickname: String,
            username: String,
            bio: String,
            avatarPath: String = "",
            publicId: String = "",
        ): UserProfileData {
            val cleanNick = nickname.trim().take(32).ifEmpty { "Позывной" }
            val cleanUser = username.trim().removePrefix("@").lowercase()
                .filter { it in 'a'..'z' || it in '0'..'9' || it == '_' }
                .take(24)
            val cleanBio = bio.trim().take(160)
            return UserProfileData(
                nickname = cleanNick,
                username = cleanUser,
                bio = cleanBio,
                avatarPath = avatarPath.trim(),
                publicId = publicId.trim(),
            )
        }
    }
}

enum class ContactTrustState(val key: String, val label: String) {
    Verified("verified", "Проверен"),
    Unverified("unverified", "Не проверен"),
    KeyChanged("key_changed", "Ключ изменился"),
    Blocked("blocked", "Заблокирован");

    companion object {
        fun fromKey(k: String?): ContactTrustState = entries.firstOrNull { it.key == k } ?: Unverified
    }
}

data class ContactEntry(
    val id: String,
    val name: String,
    val publicId: String,
    val fingerprint: String,
    val trust: ContactTrustState,
    val nodeNumber: Int = 2,
    val note: String = "",
)

object ContactBookCodec {
    fun defaults(): List<ContactEntry> = emptyList()

    fun decode(json: String?): List<ContactEntry> {
        if (json.isNullOrBlank()) return emptyList()
        return runCatching {
            val arr = JSONArray(json)
            buildList {
                for (i in 0 until arr.length()) {
                    val o = arr.getJSONObject(i)
                    add(
                        ContactEntry(
                            id = o.optString("id", "c-$i"),
                            name = o.optString("name", "Собеседник"),
                            publicId = o.optString("publicId", ""),
                            fingerprint = o.optString("fingerprint", ""),
                            trust = ContactTrustState.fromKey(o.optString("trust")),
                            nodeNumber = o.optInt("nodeNumber", 0),
                            note = o.optString("note", ""),
                        ),
                    )
                }
            }
        }.getOrElse { emptyList() }
    }

    fun encode(entries: List<ContactEntry>): String {
        val arr = JSONArray()
        entries.forEach { c ->
            arr.put(
                JSONObject().apply {
                    put("id", c.id)
                    put("name", c.name)
                    put("publicId", c.publicId)
                    put("fingerprint", c.fingerprint)
                    put("trust", c.trust.key)
                    put("nodeNumber", c.nodeNumber)
                    put("note", c.note)
                },
            )
        }
        return arr.toString()
    }

    fun markVerified(entries: List<ContactEntry>, id: String): List<ContactEntry> =
        entries.map { if (it.id == id) it.copy(trust = ContactTrustState.Verified) else it }

    fun toggleBlock(entries: List<ContactEntry>, id: String): List<ContactEntry> =
        entries.map {
            if (it.id != id) it
            else it.copy(trust = if (it.trust == ContactTrustState.Blocked) ContactTrustState.Unverified else ContactTrustState.Blocked)
        }

    fun addContact(entries: List<ContactEntry>, name: String, publicId: String, note: String = ""): List<ContactEntry> {
        val cleanName = name.trim().take(32)
        val cleanId = publicId.trim().uppercase().take(32)
        if (cleanName.isEmpty()) return entries
        val entry = ContactEntry(
            id = "c-custom-${System.currentTimeMillis()}-${entries.size}",
            name = cleanName,
            publicId = cleanId,
            fingerprint = "",
            trust = ContactTrustState.Unverified,
            nodeNumber = 0,
            note = note.trim().take(80),
        )
        return entries + entry
    }
}

/** Simple-mode plain Russian labels for personalization screens. */
object PersonalizationCopy {
    fun allLabelsForGuard(): List<String> = listOf(
        "Мой профиль",
        "Контакты и проверка ключей",
        "Обои чатов",
        "Обои чата",
        "Контуры Сириуса",
        "Однотонные цвета",
        "Градиенты",
        "Ненавязчивые узоры",
        "Своя фотография",
        "Выбрать фотографию",
        "Смайлы",
        "Жесты",
        "Природа",
        "Еда",
        "Путешествия",
        "Символы",
        "Недавние",
        "Автоблокировка",
        "Хранилище",
        "О приложении",
        "Шрифт и масштаб текста",
        "Компактный список",
        "Крупные кнопки",
        "Высокий контраст",
        "Проверен",
        "Не проверен",
        "Ключ изменился",
        "Заблокирован",
    ) + WallpaperCatalog.allBuiltInOptions.map { it.title }
}

// ==================== 4. Local Image Storage Helper (100% On-Device, Never Sent Over Radio) ====================

private suspend fun copyUriToPrivateImage(
    context: Context,
    uri: Uri,
    folderName: String,
    filePrefix: String,
    maxDimension: Int,
): String? = withContext(Dispatchers.IO) {
    runCatching {
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        context.contentResolver.openInputStream(uri)?.use { BitmapFactory.decodeStream(it, null, bounds) }
        val maxSide = max(bounds.outWidth, bounds.outHeight).coerceAtLeast(1)
        var sample = 1
        while (maxSide / sample > maxDimension) sample *= 2
        val opts = BitmapFactory.Options().apply { inSampleSize = sample }
        val bmp = context.contentResolver.openInputStream(uri)?.use { BitmapFactory.decodeStream(it, null, opts) }
            ?: return@withContext null
        val dir = File(context.filesDir, folderName).apply { mkdirs() }
        val outFile = File(dir, "${filePrefix}_${System.currentTimeMillis()}.jpg")
        FileOutputStream(outFile).use { fos ->
            bmp.compress(Bitmap.CompressFormat.JPEG, 86, fos)
        }
        bmp.recycle()
        outFile.absolutePath
    }.getOrNull()
}

@Composable
private fun rememberLocalImageBitmap(path: String?): ImageBitmap? {
    val bmp by produceState<ImageBitmap?>(initialValue = null, key1 = path) {
        value = if (path.isNullOrBlank()) null else withContext(Dispatchers.IO) {
            runCatching {
                val f = File(path)
                if (f.exists()) BitmapFactory.decodeFile(f.absolutePath)?.asImageBitmap() else null
            }.getOrNull()
        }
    }
    return bmp
}

// ==================== 5. Local Photo or Morphing M3E Avatar ====================

@Composable
fun LocalPhotoOrMorphAvatar(
    initials: String,
    avatarPath: String?,
    seedIndex: Int = 0,
    size: Dp = 44.dp,
    active: Boolean = false,
    modifier: Modifier = Modifier,
) {
    val img = rememberLocalImageBitmap(avatarPath)
    if (img != null) {
        Image(
            bitmap = img,
            contentDescription = "Аватар",
            contentScale = ContentScale.Crop,
            modifier = modifier
                .size(size)
                .clip(CircleShape)
                .border(1.5.dp, MaterialTheme.colorScheme.primary.copy(alpha = 0.55f), CircleShape),
        )
    } else {
        Box(modifier = modifier) {
            PeerAvatar(initials = initials, seedIndex = seedIndex, size = size, active = active)
        }
    }
}

// ==================== 6. WallpaperBackgroundBox ====================

@Composable
fun WallpaperBackgroundBox(
    wallpaper: ChatWallpaperSpec,
    modifier: Modifier = Modifier,
    content: @Composable BoxScope.() -> Unit,
) {
    val c = MaterialTheme.colorScheme
    val firstColor = wallpaper.colors.firstOrNull()?.let { Color(it) } ?: c.surface
    val photoBitmap = if (wallpaper.kind == WallpaperKind.Photo) rememberLocalImageBitmap(wallpaper.photoPath) else null

    Box(modifier = modifier) {
        when (wallpaper.kind) {
            WallpaperKind.Topo -> {
                Box(modifier = Modifier.fillMaxSize().background(c.surface))
                Canvas(modifier = Modifier.fillMaxSize()) {
                    val col = c.onSurface.copy(alpha = 0.045f)
                    for (k in 1..6) {
                        drawCircle(col, radius = size.minDimension * (0.18f * k), center = Offset(size.width * 0.85f, size.height * 0.22f), style = Stroke(2f))
                        drawCircle(col, radius = size.minDimension * (0.16f * k), center = Offset(size.width * 0.14f, size.height * 0.78f), style = Stroke(2f))
                    }
                }
            }
            WallpaperKind.Solid -> {
                Box(modifier = Modifier.fillMaxSize().background(firstColor))
            }
            WallpaperKind.Gradient -> {
                val cols = if (wallpaper.colors.size >= 2) wallpaper.colors.map { Color(it) } else listOf(firstColor, firstColor)
                Box(
                    modifier = Modifier
                        .fillMaxSize()
                        .background(Brush.linearGradient(colors = cols)),
                )
                Box(modifier = Modifier.fillMaxSize().background(c.surface.copy(alpha = 0.12f)))
            }
            WallpaperKind.Pattern -> {
                Box(modifier = Modifier.fillMaxSize().background(firstColor))
                Canvas(modifier = Modifier.fillMaxSize()) {
                    val contrast = if (firstColor.luminance() > 0.4f) Color.Black else Color.White
                    val ink = lerp(firstColor, contrast, 0.29f)
                    when (wallpaper.pattern) {
                        "dots" -> {
                            val step = 24.dp.toPx()
                            val r = 2.2.dp.toPx()
                            var row = 0
                            var y = step / 2f
                            while (y < size.height) {
                                var x = if (row % 2 == 0) step / 2f else 0f
                                while (x < size.width) {
                                    drawCircle(color = ink, radius = r, center = Offset(x, y))
                                    x += step
                                }
                                y += step
                                row++
                            }
                        }
                        "geometry" -> {
                            val step = 32.dp.toPx()
                            val boxSz = 12.dp.toPx()
                            val corner = CornerRadius(3.dp.toPx(), 3.dp.toPx())
                            val stroke = Stroke(width = 1.6.dp.toPx())
                            var y = step / 2f
                            while (y < size.height) {
                                var x = step / 2f
                                while (x < size.width) {
                                    drawRoundRect(
                                        color = ink,
                                        topLeft = Offset(x - boxSz / 2f, y - boxSz / 2f),
                                        size = Size(boxSz, boxSz),
                                        cornerRadius = corner,
                                        style = stroke,
                                    )
                                    x += step
                                }
                                y += step
                            }
                        }
                        else -> {
                            // Procedural waves matching _WallpaperPatternPainter
                            val stepY = 24.dp.toPx()
                            val stepX = 56.dp.toPx()
                            val amp = 12.dp.toPx()
                            val p = Path()
                            var y = 14.dp.toPx()
                            while (y < size.height + 8.dp.toPx()) {
                                p.moveTo(0f, y)
                                var x = 0f
                                while (x < size.width) {
                                    p.quadraticTo(x + stepX * 0.25f, y - amp, x + stepX * 0.5f, y)
                                    p.quadraticTo(x + stepX * 0.75f, y + amp, x + stepX, y)
                                    x += stepX
                                }
                                y += stepY
                            }
                            drawPath(path = p, color = ink, style = Stroke(width = 1.6.dp.toPx()))
                        }
                    }
                }
                Box(modifier = Modifier.fillMaxSize().background(c.surface.copy(alpha = 0.12f)))
            }
            WallpaperKind.Photo -> {
                Box(modifier = Modifier.fillMaxSize().background(Color.Black))
                if (photoBitmap != null) {
                    Image(
                        bitmap = photoBitmap,
                        contentDescription = null,
                        contentScale = ContentScale.Crop,
                        modifier = Modifier.fillMaxSize(),
                    )
                }
                Box(modifier = Modifier.fillMaxSize().background(Color.Black.copy(alpha = 0.18f)))
            }
        }
        content()
    }
}

// ==================== 7. Wallpaper Studio Sheet ====================

@OptIn(ExperimentalMaterial3Api::class, ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun WallpaperStudioSheet(
    conversationKey: String?,
    currentSpec: ChatWallpaperSpec,
    onApply: (ChatWallpaperSpec) -> Unit,
    onReset: () -> Unit,
    onDismiss: () -> Unit,
) {
    val c = MaterialTheme.colorScheme
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var draft by remember(currentSpec) { mutableStateOf(currentSpec) }
    var savingPhoto by remember { mutableStateOf(false) }

    val photoPicker = rememberLauncherForActivityResult(ActivityResultContracts.GetContent()) { uri ->
        if (uri != null) {
            savingPhoto = true
            scope.launch {
                val saved = copyUriToPrivateImage(context, uri, "wallpapers", "wp", maxDimension = 1600)
                if (saved != null) {
                    draft = ChatWallpaperSpec(
                        id = "photo-${System.currentTimeMillis()}",
                        kind = WallpaperKind.Photo,
                        colors = listOf(0xFF121519),
                        photoPath = saved,
                    )
                }
                savingPhoto = false
            }
        }
    }

    ModalBottomSheet(
        onDismissRequest = onDismiss,
        sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true),
        containerColor = c.surfaceContainerLow,
        shape = RoundedCornerShape(topStart = ExpressiveCorner.ExtraLarge, topEnd = ExpressiveCorner.ExtraLarge),
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 16.dp, vertical = 6.dp)
                .testTag("wallpaper_studio_sheet"),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                Icon(CyberLinkIcons.Wallpaper, contentDescription = null, tint = c.primary)
                Spacer(Modifier.width(10.dp))
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = if (conversationKey == null) "Обои чатов по умолчанию" else "Обои этого чата",
                        style = MaterialTheme.typography.titleLarge.emphasized(),
                    )
                    Text(
                        text = WallpaperCatalog.titleFor(draft),
                        style = MaterialTheme.typography.bodySmall,
                        color = c.onSurfaceVariant,
                    )
                }
                IconButton(onClick = onDismiss) {
                    Icon(CyberLinkIcons.Close, contentDescription = "Закрыть")
                }
            }

            // Live Bubble Preview Card
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(190.dp)
                    .clip(RoundedCornerShape(ExpressiveCorner.ExtraLarge))
                    .border(1.dp, c.outlineVariant.copy(alpha = 0.4f), RoundedCornerShape(ExpressiveCorner.ExtraLarge)),
            ) {
                WallpaperBackgroundBox(wallpaper = draft, modifier = Modifier.fillMaxSize()) {
                    Column(
                        modifier = Modifier.fillMaxSize().padding(14.dp),
                        verticalArrangement = Arrangement.Bottom,
                    ) {
                        Surface(
                            shape = RoundedCornerShape(18.dp, 18.dp, 18.dp, 4.dp),
                            color = c.surfaceContainerHighest,
                            contentColor = c.onSurface,
                        ) {
                            Text(
                                text = "Привет! Как проходит маршрут?",
                                style = MaterialTheme.typography.bodyMedium,
                                modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp),
                            )
                        }
                        Spacer(Modifier.height(6.dp))
                        Box(modifier = Modifier.fillMaxWidth(), contentAlignment = Alignment.CenterEnd) {
                            Surface(
                                shape = RoundedCornerShape(18.dp, 18.dp, 4.dp, 18.dp),
                                color = c.primaryContainer,
                                contentColor = c.onPrimaryContainer,
                            ) {
                                Text(
                                    text = "Всё хорошо, связь стабильна! 😊",
                                    style = MaterialTheme.typography.bodyMedium,
                                    modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp),
                                )
                            }
                        }
                    }
                }
            }

            WallpaperOptionStrip(
                title = "Фирменный и однотонные цвета",
                options = listOf(WallpaperCatalog.topoOption) + WallpaperCatalog.solidOptions,
                selectedId = draft.id,
                onSelect = { draft = it },
            )
            WallpaperOptionStrip(
                title = "Градиенты",
                options = WallpaperCatalog.gradientOptions,
                selectedId = draft.id,
                onSelect = { draft = it },
            )
            WallpaperOptionStrip(
                title = "Ненавязчивые узоры",
                options = WallpaperCatalog.patternOptions,
                selectedId = draft.id,
                onSelect = { draft = it },
            )

            ConcentricCard(containerColor = c.surfaceContainer) {
                Text("Своя фотография", style = MaterialTheme.typography.titleSmall.emphasized())
                Text(
                    text = "Фотография хранится только в закрытом хранилище телефона и никогда не передаётся по радиоканалу.",
                    style = MaterialTheme.typography.bodySmall,
                    color = c.onSurfaceVariant,
                )
                OutlinedButton(
                    onClick = { photoPicker.launch("image/*") },
                    enabled = !savingPhoto,
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Icon(CyberLinkIcons.Wallpaper, contentDescription = null, modifier = Modifier.size(18.dp))
                    Spacer(Modifier.width(8.dp))
                    Text(if (savingPhoto) "Сохраняем локально…" else "Выбрать фотографию из галереи")
                }
            }

            Row(
                modifier = Modifier.fillMaxWidth().padding(bottom = 18.dp),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                ExpressiveMorphButton(
                    onClick = {
                        onApply(draft)
                        onDismiss()
                    },
                    size = ExpressiveButtonSize.Small,
                    modifier = Modifier.weight(1f).testTag("wallpaper_apply_btn"),
                ) {
                    Text("Применить")
                }
                OutlinedButton(
                    onClick = {
                        onReset()
                        draft = ChatWallpaperSpec.DefaultTopo
                    },
                ) {
                    Text("Сбросить")
                }
            }
        }
    }
}

@Composable
private fun WallpaperOptionStrip(
    title: String,
    options: List<WallpaperOption>,
    selectedId: String,
    onSelect: (ChatWallpaperSpec) -> Unit,
) {
    val c = MaterialTheme.colorScheme
    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Text(title, style = MaterialTheme.typography.labelLarge.emphasized(), color = c.primary)
        Row(
            modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            options.forEach { opt ->
                val selected = opt.spec.id == selectedId
                Surface(
                    onClick = { onSelect(opt.spec) },
                    shape = RoundedCornerShape(16.dp),
                    border = BorderStroke(if (selected) 2.5.dp else 1.dp, if (selected) c.primary else c.outlineVariant),
                    modifier = Modifier.width(108.dp).height(104.dp).testTag("wp_${opt.spec.id}"),
                ) {
                    Column(modifier = Modifier.fillMaxSize()) {
                        WallpaperBackgroundBox(
                            wallpaper = opt.spec,
                            modifier = Modifier.fillMaxWidth().weight(1f),
                        ) {
                            if (selected) {
                                Surface(
                                    shape = CircleShape,
                                    color = c.primary,
                                    contentColor = c.onPrimary,
                                    modifier = Modifier.align(Alignment.Center).size(26.dp),
                                ) {
                                    Box(contentAlignment = Alignment.Center) {
                                        Icon(CyberLinkIcons.Check, contentDescription = null, modifier = Modifier.size(16.dp))
                                    }
                                }
                            }
                        }
                        Box(
                            modifier = Modifier.fillMaxWidth().background(c.surfaceContainerLow).padding(horizontal = 4.dp, vertical = 4.dp),
                            contentAlignment = Alignment.Center,
                        ) {
                            Text(
                                text = opt.title,
                                style = MaterialTheme.typography.labelSmall,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                        }
                    }
                }
            }
        }
    }
}

// ==================== 8. 6-Category Russian Emoji Picker Sheet ====================

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun EmojiPickerSheet(
    recentEmojis: List<String>,
    onPick: (String) -> Unit,
    onDismiss: () -> Unit,
) {
    val c = MaterialTheme.colorScheme
    val haptic = LocalHapticFeedback.current
    var selectedCategory by remember { mutableIntStateOf(0) } // 0 = Недавние, 1..6 = categories

    val shownEmojis = remember(selectedCategory, recentEmojis) {
        if (selectedCategory == 0) {
            (recentEmojis + EmojiCatalog.categories.first().emojis).distinct()
        } else {
            EmojiCatalog.categories[selectedCategory - 1].emojis
        }
    }
    val heading = if (selectedCategory == 0) "Недавние и популярные" else EmojiCatalog.categories[selectedCategory - 1].title

    ModalBottomSheet(
        onDismissRequest = onDismiss,
        containerColor = c.surfaceContainerLow,
        shape = RoundedCornerShape(topStart = ExpressiveCorner.ExtraLarge, topEnd = ExpressiveCorner.ExtraLarge),
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .heightIn(min = 320.dp, max = 420.dp)
                .padding(bottom = 12.dp)
                .testTag("emoji_picker_sheet"),
        ) {
            Row(
                modifier = Modifier.fillMaxWidth().padding(horizontal = 18.dp, vertical = 4.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(heading, style = MaterialTheme.typography.titleMedium.emphasized(), modifier = Modifier.weight(1f))
                IconButton(onClick = onDismiss) {
                    Icon(CyberLinkIcons.Close, contentDescription = "Закрыть")
                }
            }

            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .horizontalScroll(rememberScrollState())
                    .padding(horizontal = 12.dp, vertical = 4.dp),
                horizontalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                FilterChip(
                    selected = selectedCategory == 0,
                    onClick = { selectedCategory = 0 },
                    label = { Text("Недавние") },
                )
                EmojiCatalog.categories.forEachIndexed { idx, cat ->
                    FilterChip(
                        selected = selectedCategory == idx + 1,
                        onClick = { selectedCategory = idx + 1 },
                        label = { Text(cat.title) },
                    )
                }
            }

            LazyVerticalGrid(
                columns = GridCells.Adaptive(minSize = 48.dp),
                contentPadding = PaddingValues(horizontal = 12.dp, vertical = 8.dp),
                horizontalArrangement = Arrangement.spacedBy(4.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp),
                modifier = Modifier.fillMaxWidth().weight(1f),
            ) {
                items(shownEmojis, key = { "em-$selectedCategory-$it" }) { emoji ->
                    Box(
                        modifier = Modifier
                            .size(48.dp)
                            .clip(RoundedCornerShape(14.dp))
                            .clickable {
                                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                onPick(emoji)
                            },
                        contentAlignment = Alignment.Center,
                    ) {
                        Text(text = emoji, fontSize = 26.sp, textAlign = TextAlign.Center)
                    }
                }
            }
        }
    }
}

// ==================== 9. Own Local Profile & Photo Avatar Sheet ====================

@OptIn(ExperimentalMaterial3Api::class, ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun OwnProfileSheet(
    ui: RadioUiState,
    vm: CyberLinkViewModel,
    onDismiss: () -> Unit,
) {
    val c = MaterialTheme.colorScheme
    val context = LocalContext.current
    val clipboard = LocalClipboardManager.current
    val scope = rememberCoroutineScope()
    val profile = remember(ui.prefs, ui.nodeState?.node) { vm.ownProfile() }

    var nickDraft by remember(profile.nickname) { mutableStateOf(profile.nickname) }
    var userDraft by remember(profile.username) { mutableStateOf(profile.username) }
    var bioDraft by remember(profile.bio) { mutableStateOf(profile.bio) }
    var savingAvatar by remember { mutableStateOf(false) }

    val avatarPicker = rememberLauncherForActivityResult(ActivityResultContracts.GetContent()) { uri ->
        if (uri != null) {
            savingAvatar = true
            scope.launch {
                val saved = copyUriToPrivateImage(context, uri, "avatars", "avatar", maxDimension = 512)
                if (saved != null) {
                    vm.setProfileAvatarPath(saved)
                    vm.emitSnack("Фотография профиля сохранена локально")
                }
                savingAvatar = false
            }
        }
    }

    ModalBottomSheet(
        onDismissRequest = onDismiss,
        sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true),
        containerColor = c.surfaceContainerLow,
        shape = RoundedCornerShape(topStart = ExpressiveCorner.ExtraLarge, topEnd = ExpressiveCorner.ExtraLarge),
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 16.dp, vertical = 6.dp)
                .testTag("own_profile_sheet"),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                Text("Мой профиль", style = MaterialTheme.typography.headlineSmall.emphasized(), modifier = Modifier.weight(1f))
                IconButton(onClick = onDismiss) { Icon(CyberLinkIcons.Close, contentDescription = "Закрыть") }
            }

            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(14.dp),
            ) {
                LocalPhotoOrMorphAvatar(
                    initials = UserProfileData.sanitize(nickDraft, userDraft, bioDraft).initials,
                    avatarPath = ui.prefs.profileAvatarPath,
                    seedIndex = 0,
                    size = 76.dp,
                    active = true,
                )
                Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    OutlinedButton(
                        onClick = { avatarPicker.launch("image/*") },
                        enabled = !savingAvatar,
                        modifier = Modifier.fillMaxWidth(),
                    ) {
                        Text(if (savingAvatar) "Сохраняем…" else "Выбрать фото аватара")
                    }
                    if (ui.prefs.profileAvatarPath.isNotBlank()) {
                        TextButton(onClick = { vm.setProfileAvatarPath("") }) {
                            Text("Удалить фото", color = c.error)
                        }
                    }
                }
            }

            OutlinedTextField(
                value = nickDraft,
                onValueChange = { nickDraft = it.take(32) },
                label = { Text("Ник или позывной") },
                singleLine = true,
                modifier = Modifier.fillMaxWidth().testTag("profile_nick_input"),
            )
            OutlinedTextField(
                value = userDraft,
                onValueChange = { userDraft = it.removePrefix("@").take(24) },
                label = { Text("Имя пользователя (@username)") },
                prefix = { Text("@") },
                singleLine = true,
                modifier = Modifier.fillMaxWidth(),
            )
            OutlinedTextField(
                value = bioDraft,
                onValueChange = { bioDraft = it.take(160) },
                label = { Text("О себе (${bioDraft.length}/160)") },
                minLines = 2,
                maxLines = 4,
                modifier = Modifier.fillMaxWidth(),
            )

            ConcentricCard(containerColor = c.surfaceContainer) {
                Text("Идентификатор узла", style = MaterialTheme.typography.labelLarge.emphasized(), color = c.primary)
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    val shownId = profile.publicId.ifBlank { HumanCopy.NO_DATA }
                    Text(
                        text = shownId,
                        style = MaterialTheme.typography.titleMedium.copy(fontFamily = FontFamily.Monospace).tabular(),
                        modifier = Modifier.weight(1f),
                    )
                    if (profile.publicId.isNotBlank() && profile.publicId != HumanCopy.NO_DATA) {
                        OutlinedButton(
                            onClick = {
                                clipboard.setText(AnnotatedString(profile.publicId))
                                vm.emitSnack("ID скопирован в буфер обмена")
                            },
                        ) {
                            Icon(CyberLinkIcons.Copy, contentDescription = null, modifier = Modifier.size(16.dp))
                            Spacer(Modifier.width(6.dp))
                            Text("Копировать")
                        }
                    }
                }
                Text(
                    text = "Профиль, имя и фотография хранятся только локально в этом телефоне и не передаются в эфир без вашего согласия.",
                    style = MaterialTheme.typography.bodySmall,
                    color = c.onSurfaceVariant,
                )
            }

            ExpressiveMorphButton(
                onClick = {
                    vm.updateOwnProfile(nickDraft, userDraft, bioDraft)
                    onDismiss()
                },
                size = ExpressiveButtonSize.Medium,
                modifier = Modifier.fillMaxWidth().padding(bottom = 16.dp).testTag("profile_save_btn"),
            ) {
                Text("Сохранить профиль")
            }
        }
    }
}

// ==================== 10. Contacts Book & Key Verification Sheet ====================

@OptIn(ExperimentalMaterial3Api::class, ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun ContactsBookSheet(
    ui: RadioUiState,
    vm: CyberLinkViewModel,
    onOpenDirectChat: () -> Unit,
    onDismiss: () -> Unit,
) {
    val c = MaterialTheme.colorScheme
    val contacts = remember(ui.prefs.contactsJson) {
        vm.contactsList()
    }
    val pairedState = ui.nodeState
    var search by remember { mutableStateOf("") }
    var showAddForm by remember { mutableStateOf(false) }
    var newName by remember { mutableStateOf("") }
    var newId by remember { mutableStateOf("") }
    var newNote by remember { mutableStateOf("") }

    val filtered = contacts.filter {
        search.isBlank() ||
            it.name.contains(search, ignoreCase = true) ||
            it.publicId.contains(search, ignoreCase = true) ||
            it.note.contains(search, ignoreCase = true)
    }

    ModalBottomSheet(
        onDismissRequest = onDismiss,
        sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true),
        containerColor = c.surfaceContainerLow,
        shape = RoundedCornerShape(topStart = ExpressiveCorner.ExtraLarge, topEnd = ExpressiveCorner.ExtraLarge),
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 16.dp, vertical = 6.dp)
                .testTag("contacts_book_sheet"),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                Icon(CyberLinkIcons.Contacts, contentDescription = null, tint = c.primary)
                Spacer(Modifier.width(10.dp))
                Text("Контакты и проверка ключей", style = MaterialTheme.typography.titleLarge.emphasized(), modifier = Modifier.weight(1f))
                TextButton(onClick = { showAddForm = !showAddForm }) {
                    Text(if (showAddForm) "Скрыть" else "+ Добавить")
                }
            }

            OutlinedTextField(
                value = search,
                onValueChange = { search = it },
                placeholder = { Text("Поиск по имени или ID") },
                leadingIcon = { Icon(CyberLinkIcons.Search, contentDescription = null, modifier = Modifier.size(18.dp)) },
                singleLine = true,
                modifier = Modifier.fillMaxWidth(),
            )

            AnimatedVisibility(visible = showAddForm) {
                ConcentricCard(containerColor = c.surfaceContainer) {
                    Text("Новый контакт", style = MaterialTheme.typography.titleSmall.emphasized())
                    OutlinedTextField(
                        value = newName,
                        onValueChange = { newName = it.take(32) },
                        label = { Text("Имя или позывной") },
                        singleLine = true,
                        modifier = Modifier.fillMaxWidth(),
                    )
                    OutlinedTextField(
                        value = newId,
                        onValueChange = { newId = it.take(32) },
                        label = { Text("Публичный ID (необязательно)") },
                        placeholder = { Text("CL433-N4-123456") },
                        singleLine = true,
                        modifier = Modifier.fillMaxWidth(),
                    )
                    OutlinedTextField(
                        value = newNote,
                        onValueChange = { newNote = it.take(80) },
                        label = { Text("Заметка") },
                        singleLine = true,
                        modifier = Modifier.fillMaxWidth(),
                    )
                    ExpressiveMorphButton(
                        onClick = {
                            if (newName.isNotBlank()) {
                                vm.addContactEntry(newName, newId, newNote)
                                newName = ""; newId = ""; newNote = ""; showAddForm = false
                            }
                        },
                        enabled = newName.isNotBlank(),
                        size = ExpressiveButtonSize.Small,
                        modifier = Modifier.fillMaxWidth(),
                    ) {
                        Text("Добавить контакт")
                    }
                }
            }

            if (pairedState != null && pairedState.e2ee) {
                ConcentricCard(containerColor = c.primaryContainer, contentColor = c.onPrimaryContainer) {
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                        PeerAvatar(
                            initials = UserProfileData.sanitize(vm.peerDisplayName(), "", "").initials,
                            seedIndex = 0,
                            size = 44.dp,
                            active = true,
                        )
                        Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                            Text(vm.peerDisplayName(), style = MaterialTheme.typography.titleMedium.emphasized())
                            Text(
                                text = "Отпечаток ключа: ${pairedState.peerFp ?: HumanCopy.NO_DATA}",
                                style = MaterialTheme.typography.labelSmall.copy(fontFamily = FontFamily.Monospace).tabular(),
                            )
                        }
                        OutlinedButton(onClick = {
                            onDismiss()
                            onOpenDirectChat()
                        }) { Text("Чат") }
                    }
                }
            }

            if (filtered.isEmpty() && pairedState?.e2ee != true) {
                Text(
                    text = "Контактов пока нет. Подружите рацию со второй рацией или добавьте заметку вручную.",
                    style = MaterialTheme.typography.bodyMedium,
                    color = c.onSurfaceVariant,
                    modifier = Modifier.padding(vertical = 12.dp),
                )
            }

            filtered.forEachIndexed { idx, entry ->
                val (badgeBg, badgeFg) = when (entry.trust) {
                    ContactTrustState.Verified -> c.primaryContainer to c.onPrimaryContainer
                    ContactTrustState.Unverified -> c.secondaryContainer to c.onSecondaryContainer
                    ContactTrustState.KeyChanged -> c.tertiaryContainer to c.onTertiaryContainer
                    ContactTrustState.Blocked -> c.errorContainer to c.onErrorContainer
                }
                ConcentricCard(containerColor = c.surfaceContainer) {
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                        PeerAvatar(
                            initials = UserProfileData.sanitize(entry.name, "", "").initials,
                            seedIndex = idx,
                            size = 44.dp,
                            active = entry.trust == ContactTrustState.Verified,
                        )
                        Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                Text(entry.name, style = MaterialTheme.typography.titleMedium.emphasized(), maxLines = 1, overflow = TextOverflow.Ellipsis)
                                Surface(shape = CircleShape, color = badgeBg, contentColor = badgeFg) {
                                    Text(
                                        text = entry.trust.label,
                                        style = MaterialTheme.typography.labelSmall.emphasized(),
                                        modifier = Modifier.padding(horizontal = 8.dp, vertical = 2.dp),
                                    )
                                }
                            }
                            val fpLabel = entry.fingerprint.ifBlank { HumanCopy.NO_DATA }
                            val idPart = entry.publicId.ifBlank { HumanCopy.NO_DATA }
                            Text(
                                text = "$idPart · отпечаток $fpLabel",
                                style = MaterialTheme.typography.labelSmall.copy(fontFamily = FontFamily.Monospace).tabular(),
                                color = c.onSurfaceVariant,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                            if (entry.note.isNotBlank()) {
                                Text(entry.note, style = MaterialTheme.typography.bodySmall, color = c.onSurfaceVariant)
                            }
                        }
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
                        if (entry.trust != ContactTrustState.Verified && entry.trust != ContactTrustState.Blocked) {
                            OutlinedButton(onClick = { vm.verifyContactEntry(entry.id) }) {
                                Icon(CyberLinkIcons.Shield, contentDescription = null, modifier = Modifier.size(16.dp))
                                Spacer(Modifier.width(4.dp))
                                Text("Подтвердить")
                            }
                        }
                        if (entry.trust != ContactTrustState.Blocked) {
                            OutlinedButton(
                                onClick = {
                                    onDismiss()
                                    onOpenDirectChat()
                                },
                            ) {
                                Text("Чат")
                            }
                        }
                        Spacer(Modifier.weight(1f))
                        TextButton(onClick = { vm.toggleBlockContactEntry(entry.id) }) {
                            Text(
                                text = if (entry.trust == ContactTrustState.Blocked) "Разблокировать" else "Блок",
                                color = if (entry.trust == ContactTrustState.Blocked) c.primary else c.error,
                            )
                        }
                    }
                }
            }
            Spacer(Modifier.height(14.dp))
        }
    }
}

// ==================== 11. Storage, Auto-Lock & Official About Cyber-Link Sheet ====================

@OptIn(ExperimentalMaterial3Api::class, ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun StorageAndAboutSheet(
    ui: RadioUiState,
    vm: CyberLinkViewModel,
    onDismiss: () -> Unit,
) {
    val c = MaterialTheme.colorScheme
    val msgCount = (ui.nodeState?.msgs?.size ?: 0) + ui.squadMsgs.size + ui.dropMsgs.size + ui.blackBoxMsgs.size
    val queueCount = ui.outbox.size

    ModalBottomSheet(
        onDismissRequest = onDismiss,
        sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true),
        containerColor = c.surfaceContainerLow,
        shape = RoundedCornerShape(topStart = ExpressiveCorner.ExtraLarge, topEnd = ExpressiveCorner.ExtraLarge),
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 16.dp, vertical = 6.dp)
                .testTag("storage_about_sheet"),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            // Cyber-Link Brand Header
            ConcentricCard(containerColor = c.primaryContainer, contentColor = c.onPrimaryContainer) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(14.dp),
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Image(
                        painter = painterResource(R.drawable.brand_cyber_link_icon),
                        contentDescription = "Cyber-Link",
                        modifier = Modifier.size(64.dp).clip(RoundedCornerShape(16.dp)),
                    )
                    Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                        Text("Cyber-Link 433", style = MaterialTheme.typography.headlineSmall.emphasized())
                        Text("Версия 3.2 · Автономная защищённая связь", style = MaterialTheme.typography.bodySmall)
                        Text(
                            "Сборка Сириус · Material 3",
                            style = MaterialTheme.typography.labelSmall,
                            color = c.onPrimaryContainer.copy(alpha = 0.82f),
                        )
                    }
                    Image(
                        painter = painterResource(R.drawable.brand_device_radio),
                        contentDescription = "Рация Cyber-Link",
                        modifier = Modifier.size(52.dp).clip(RoundedCornerShape(12.dp)),
                    )
                }
            }

            // Auto-Lock Timeout selector
            ConcentricCard(containerColor = c.surfaceContainer) {
                Text("Автоблокировка экрана", style = MaterialTheme.typography.titleMedium.emphasized())
                Text(
                    text = "Через сколько секунд в фоне приложение запросит код-пароль при возврате.",
                    style = MaterialTheme.typography.bodySmall,
                    color = c.onSurfaceVariant,
                )
                ExpressiveConnectedGroup(
                    options = AutoLockTimeout.entries,
                    selected = ui.prefs.autoLockTimeout,
                    labelOf = { it.label },
                    onSelect = { vm.setAutoLockTimeout(it) },
                )
            }

            // Local Storage Stats & Cleanup
            ConcentricCard(containerColor = c.surfaceContainer) {
                Text("Локальное хранилище", style = MaterialTheme.typography.titleMedium.emphasized())
                Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    Surface(shape = RoundedCornerShape(16.dp), color = c.surfaceContainerHigh, modifier = Modifier.weight(1f)) {
                        Column(modifier = Modifier.padding(12.dp)) {
                            Text("Сообщений", style = MaterialTheme.typography.labelSmall, color = c.onSurfaceVariant)
                            Text("$msgCount", style = MaterialTheme.typography.headlineSmall.emphasized().tabular())
                        }
                    }
                    Surface(shape = RoundedCornerShape(16.dp), color = c.surfaceContainerHigh, modifier = Modifier.weight(1f)) {
                        Column(modifier = Modifier.padding(12.dp)) {
                            Text("В очереди", style = MaterialTheme.typography.labelSmall, color = c.onSurfaceVariant)
                            Text("$queueCount", style = MaterialTheme.typography.headlineSmall.emphasized().tabular())
                        }
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
                    OutlinedButton(
                        onClick = { vm.clearLocalQueue() },
                        modifier = Modifier.weight(1f),
                    ) {
                        Text("Очистить очередь", maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                    OutlinedButton(
                        onClick = { vm.clearLocalHistory() },
                        modifier = Modifier.weight(1f),
                    ) {
                        Text("Очистить историю", color = c.error, maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                }
                ExpressiveMorphButton(
                    onClick = {
                        onDismiss()
                        vm.lockSessionNow()
                    },
                    tonal = true,
                    size = ExpressiveButtonSize.Small,
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Icon(CyberLinkIcons.Lock, contentDescription = null, modifier = Modifier.size(18.dp))
                    Spacer(Modifier.width(8.dp))
                    Text("Заблокировать сессию сейчас")
                }
            }

            Spacer(Modifier.height(12.dp))
        }
    }
}
