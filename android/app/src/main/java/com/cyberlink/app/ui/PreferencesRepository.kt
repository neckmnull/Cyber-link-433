package com.cyberlink.app.ui

import android.content.Context
import androidx.datastore.preferences.core.booleanPreferencesKey
import androidx.datastore.preferences.core.edit
import androidx.datastore.preferences.core.intPreferencesKey
import androidx.datastore.preferences.core.stringPreferencesKey
import androidx.datastore.preferences.preferencesDataStore
import com.cyberlink.app.core.TransportKind
import com.cyberlink.app.ui.theme.AppFontChoice
import com.cyberlink.app.ui.theme.AutoLockTimeout
import com.cyberlink.app.ui.theme.DarkPreference
import com.cyberlink.app.ui.theme.ThemeSeed
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.map

private val Context.cyberLinkDataStore by preferencesDataStore(name = "cyberlink_prefs")

data class AppPrefs(
    val themeSeed: ThemeSeed = ThemeSeed.Dynamic,
    val darkPref: DarkPreference = DarkPreference.System,
    val pureBlackDark: Boolean = false,
    val reducedMotion: Boolean = false,
    val fontChoice: AppFontChoice = AppFontChoice.RobotoFlex,
    val textScalePct: Int = 100,
    val compactDensity: Boolean = false,
    val largeTargets: Boolean = false,
    val highContrast: Boolean = false,
    val autoLockTimeout: AutoLockTimeout = AutoLockTimeout.Min5,
    val isProMode: Boolean = false,
    val transportKind: TransportKind = TransportKind.Wifi,
    val wifiHost: String = "http://192.168.4.1",
    val peerName1: String = "Фёдор",
    val peerName2: String = "Анна",
    val profileNickname: String = "Позывной Сириус",
    val profileUsername: String = "sirius_433",
    val profileBio: String = "Полевой оператор Cyber-Link",
    val profileAvatarPath: String = "",
    val defaultWallpaperSpec: String = "topo",
    val channelWallpapersJson: String = "{}",
    val recentEmojisCsv: String = "😀,😂,😊,❤️,👍,🙏,✨,🔥",
    val contactsJson: String = "",
) {
    val textScale: Float get() = (textScalePct.coerceIn(85, 135)) / 100f
}

class PreferencesRepository(private val context: Context) {
    private object Keys {
        val THEME_SEED = stringPreferencesKey("theme_seed")
        val DARK_PREF = stringPreferencesKey("dark_pref")
        val PURE_BLACK = booleanPreferencesKey("pure_black_dark")
        val REDUCED_MOTION = booleanPreferencesKey("reduced_motion")
        val FONT_CHOICE = stringPreferencesKey("font_choice")
        val TEXT_SCALE_PCT = intPreferencesKey("text_scale_pct")
        val COMPACT_DENSITY = booleanPreferencesKey("compact_density")
        val LARGE_TARGETS = booleanPreferencesKey("large_targets")
        val HIGH_CONTRAST = booleanPreferencesKey("high_contrast")
        val AUTO_LOCK = stringPreferencesKey("auto_lock_timeout")
        val PRO_MODE = booleanPreferencesKey("pro_mode")
        val TRANSPORT_KIND = stringPreferencesKey("transport_kind")
        val WIFI_HOST = stringPreferencesKey("wifi_host")
        val PEER_NAME_1 = stringPreferencesKey("peer_name_1")
        val PEER_NAME_2 = stringPreferencesKey("peer_name_2")
        val PROFILE_NICK = stringPreferencesKey("profile_nickname")
        val PROFILE_USER = stringPreferencesKey("profile_username")
        val PROFILE_BIO = stringPreferencesKey("profile_bio")
        val PROFILE_AVATAR = stringPreferencesKey("profile_avatar_path")
        val DEFAULT_WALLPAPER = stringPreferencesKey("default_wallpaper_spec")
        val CHANNEL_WALLPAPERS = stringPreferencesKey("channel_wallpapers_json")
        val RECENT_EMOJIS = stringPreferencesKey("recent_emojis_csv")
        val CONTACTS_JSON = stringPreferencesKey("contacts_json")
    }

    val prefs: Flow<AppPrefs> = context.cyberLinkDataStore.data.map { p ->
        AppPrefs(
            themeSeed = ThemeSeed.fromKey(p[Keys.THEME_SEED]),
            darkPref = DarkPreference.fromKey(p[Keys.DARK_PREF]),
            pureBlackDark = p[Keys.PURE_BLACK] ?: false,
            reducedMotion = p[Keys.REDUCED_MOTION] ?: false,
            fontChoice = AppFontChoice.fromKey(p[Keys.FONT_CHOICE]),
            textScalePct = (p[Keys.TEXT_SCALE_PCT] ?: 100).coerceIn(85, 135),
            compactDensity = p[Keys.COMPACT_DENSITY] ?: false,
            largeTargets = p[Keys.LARGE_TARGETS] ?: false,
            highContrast = p[Keys.HIGH_CONTRAST] ?: false,
            autoLockTimeout = AutoLockTimeout.fromKey(p[Keys.AUTO_LOCK]),
            isProMode = p[Keys.PRO_MODE] ?: false,
            transportKind = TransportKind.fromKey(p[Keys.TRANSPORT_KIND]),
            wifiHost = p[Keys.WIFI_HOST] ?: "http://192.168.4.1",
            peerName1 = p[Keys.PEER_NAME_1] ?: "Фёдор",
            peerName2 = p[Keys.PEER_NAME_2] ?: "Анна",
            profileNickname = p[Keys.PROFILE_NICK] ?: "Позывной Сириус",
            profileUsername = p[Keys.PROFILE_USER] ?: "sirius_433",
            profileBio = p[Keys.PROFILE_BIO] ?: "Полевой оператор Cyber-Link",
            profileAvatarPath = p[Keys.PROFILE_AVATAR] ?: "",
            defaultWallpaperSpec = p[Keys.DEFAULT_WALLPAPER] ?: "topo",
            channelWallpapersJson = p[Keys.CHANNEL_WALLPAPERS] ?: "{}",
            recentEmojisCsv = p[Keys.RECENT_EMOJIS] ?: "😀,😂,😊,❤️,👍,🙏,✨,🔥",
            contactsJson = p[Keys.CONTACTS_JSON] ?: "",
        )
    }

    suspend fun setThemeSeed(seed: ThemeSeed) {
        context.cyberLinkDataStore.edit { it[Keys.THEME_SEED] = seed.key }
    }

    suspend fun setDarkPref(pref: DarkPreference) {
        context.cyberLinkDataStore.edit { it[Keys.DARK_PREF] = pref.key }
    }

    suspend fun setPureBlackDark(enabled: Boolean) {
        context.cyberLinkDataStore.edit { it[Keys.PURE_BLACK] = enabled }
    }

    suspend fun setReducedMotion(enabled: Boolean) {
        context.cyberLinkDataStore.edit { it[Keys.REDUCED_MOTION] = enabled }
    }

    suspend fun setFontChoice(choice: AppFontChoice) {
        context.cyberLinkDataStore.edit { it[Keys.FONT_CHOICE] = choice.key }
    }

    suspend fun setTextScalePct(pct: Int) {
        context.cyberLinkDataStore.edit { it[Keys.TEXT_SCALE_PCT] = pct.coerceIn(85, 135) }
    }

    suspend fun setCompactDensity(enabled: Boolean) {
        context.cyberLinkDataStore.edit { it[Keys.COMPACT_DENSITY] = enabled }
    }

    suspend fun setLargeTargets(enabled: Boolean) {
        context.cyberLinkDataStore.edit { it[Keys.LARGE_TARGETS] = enabled }
    }

    suspend fun setHighContrast(enabled: Boolean) {
        context.cyberLinkDataStore.edit { it[Keys.HIGH_CONTRAST] = enabled }
    }

    suspend fun setAutoLockTimeout(timeout: AutoLockTimeout) {
        context.cyberLinkDataStore.edit { it[Keys.AUTO_LOCK] = timeout.key }
    }

    suspend fun setProMode(enabled: Boolean) {
        context.cyberLinkDataStore.edit { it[Keys.PRO_MODE] = enabled }
    }

    suspend fun setTransportKind(kind: TransportKind) {
        context.cyberLinkDataStore.edit { it[Keys.TRANSPORT_KIND] = kind.key }
    }

    suspend fun setWifiHost(host: String) {
        context.cyberLinkDataStore.edit { it[Keys.WIFI_HOST] = host.trim().ifEmpty { "http://192.168.4.1" } }
    }

    suspend fun setPeerName(nodeId: Int, name: String) {
        val clean = name.trim().take(32)
        if (clean.isEmpty()) return
        context.cyberLinkDataStore.edit {
            if (nodeId == 1) it[Keys.PEER_NAME_1] = clean else it[Keys.PEER_NAME_2] = clean
        }
    }

    suspend fun setProfile(nickname: String, username: String, bio: String) {
        val cleanNick = nickname.trim().take(32).ifEmpty { "Позывной Сириус" }
        val cleanUser = username.trim().removePrefix("@").lowercase()
            .filter { it in 'a'..'z' || it in '0'..'9' || it == '_' }.take(24)
        val cleanBio = bio.trim().take(160)
        context.cyberLinkDataStore.edit {
            it[Keys.PROFILE_NICK] = cleanNick
            it[Keys.PROFILE_USER] = cleanUser
            it[Keys.PROFILE_BIO] = cleanBio
        }
    }

    suspend fun setProfileAvatarPath(path: String) {
        context.cyberLinkDataStore.edit { it[Keys.PROFILE_AVATAR] = path.trim() }
    }

    suspend fun setDefaultWallpaperSpec(spec: String) {
        context.cyberLinkDataStore.edit { it[Keys.DEFAULT_WALLPAPER] = spec }
    }

    suspend fun setChannelWallpapersJson(json: String) {
        context.cyberLinkDataStore.edit { it[Keys.CHANNEL_WALLPAPERS] = json }
    }

    suspend fun setRecentEmojisCsv(csv: String) {
        context.cyberLinkDataStore.edit { it[Keys.RECENT_EMOJIS] = csv }
    }

    suspend fun setContactsJson(json: String) {
        context.cyberLinkDataStore.edit { it[Keys.CONTACTS_JSON] = json }
    }
}
