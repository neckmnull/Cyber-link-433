package com.cyberlink.app.ui.screens

import android.content.Intent
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.AssistChip
import androidx.compose.material3.CircularWavyProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearWavyProgressIndicator
import androidx.compose.material3.LoadingIndicator
import androidx.compose.material3.MaterialShapes
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.MediumFlexibleTopAppBar
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.material3.minimumInteractiveComponentSize
import androidx.compose.material3.toShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.cyberlink.app.R
import com.cyberlink.app.core.HumanCopy
import com.cyberlink.app.core.MissionPreset
import com.cyberlink.app.core.NodeState
import com.cyberlink.app.core.RfLabMath
import com.cyberlink.app.core.TransportKind
import com.cyberlink.app.ui.CyberLinkViewModel
import com.cyberlink.app.ui.ProLabPage
import com.cyberlink.app.ui.RadioUiState
import com.cyberlink.app.ui.theme.AppFontChoice
import com.cyberlink.app.ui.theme.ConcentricCard
import com.cyberlink.app.ui.theme.CyberLinkIcons
import com.cyberlink.app.ui.theme.DarkPreference
import com.cyberlink.app.ui.theme.ExpressiveButtonSize
import com.cyberlink.app.ui.theme.ExpressiveConnectedGroup
import com.cyberlink.app.ui.theme.ExpressiveCorner
import com.cyberlink.app.ui.theme.ExpressiveMorphButton
import com.cyberlink.app.ui.theme.ExpressiveSettingsRow
import com.cyberlink.app.ui.theme.SegmentedSettingsGroup
import com.cyberlink.app.ui.theme.ThemePaletteSwatchCard
import com.cyberlink.app.ui.theme.ThemeSeed
import com.cyberlink.app.ui.theme.emphasized
import com.cyberlink.app.ui.theme.supportsMaterialYouWallpaper
import com.cyberlink.app.ui.theme.tabular
import kotlinx.coroutines.delay
import java.util.Locale
import kotlin.math.roundToInt

@OptIn(ExperimentalMaterial3Api::class, ExperimentalMaterial3ExpressiveApi::class, ExperimentalLayoutApi::class)
@Composable
fun RadioSettingsScreen(
    ui: RadioUiState,
    vm: CyberLinkViewModel,
    onOpenLab: (ProLabPage) -> Unit,
    onOpenSimSheet: () -> Unit,
    onOpenDirectChat: () -> Unit = {},
    modifier: Modifier = Modifier,
) {
    val c = MaterialTheme.colorScheme
    val state = ui.nodeState
    var showWifiDialog by remember { mutableStateOf(false) }
    var showProfileSheet by remember { mutableStateOf(false) }
    var showContactsSheet by remember { mutableStateOf(false) }
    var showDefaultWallpaperSheet by remember { mutableStateOf(false) }
    var showStorageAboutSheet by remember { mutableStateOf(false) }
    var wifiDraft by remember(ui.prefs.wifiHost) { mutableStateOf(ui.prefs.wifiHost) }
    var nowMs by remember { mutableLongStateOf(System.currentTimeMillis()) }

    LaunchedEffect(ui.batterySwapStartedAtMs) {
        while (ui.batterySwapStartedAtMs > 0L) {
            nowMs = System.currentTimeMillis()
            delay(250L)
        }
    }

    val darkPreview = when (ui.prefs.darkPref) {
        DarkPreference.Dark -> true
        DarkPreference.Light -> false
        DarkPreference.System -> isSystemInDarkTheme()
    }

    Column(modifier = modifier.fillMaxSize().background(c.surface)) {
        MediumFlexibleTopAppBar(
            colors = TopAppBarDefaults.topAppBarColors(containerColor = c.surface),
            title = { Text("Рация", style = MaterialTheme.typography.headlineMedium.emphasized()) },
        )

        Column(
            modifier = Modifier
                .weight(1f)
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 16.dp, vertical = 8.dp),
            verticalArrangement = Arrangement.spacedBy(16.dp),
        ) {
            ConcentricCard(
                containerColor = c.primaryContainer,
                contentColor = c.onPrimaryContainer,
                borderAlpha = 0.22f,
            ) {
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(16.dp),
                ) {
                    Surface(
                        shape = MaterialShapes.Cookie12Sided.toShape(),
                        color = c.primary,
                        contentColor = c.onPrimary,
                        modifier = Modifier.size(66.dp),
                    ) {
                        Box(contentAlignment = Alignment.Center) {
                            Icon(CyberLinkIcons.DeviceRadio, contentDescription = null, modifier = Modifier.size(34.dp))
                        }
                    }
                    Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                        Text(
                            text = state?.node?.let { "Рация #$it" } ?: "Рация (${HumanCopy.NO_DATA})",
                            style = MaterialTheme.typography.headlineSmall.emphasized(),
                        )
                        Text(
                            text = state?.let { HumanCopy.batterySummary(it) } ?: (ui.connectionError ?: "Нет соединения"),
                            style = MaterialTheme.typography.bodyMedium.tabular(),
                        )
                        Text(
                            text = ui.transportLabel,
                            style = MaterialTheme.typography.labelMedium,
                            color = c.onPrimaryContainer.copy(alpha = 0.82f),
                        )
                    }
                    Image(
                        painter = painterResource(R.drawable.brand_cyber_link_icon),
                        contentDescription = "Cyber-Link",
                        modifier = Modifier.size(44.dp).clip(RoundedCornerShape(12.dp)),
                    )
                }

                if (ui.batterySwapStartedAtMs > 0L) {
                    val leftSec = (20f - (nowMs - ui.batterySwapStartedAtMs) / 1000f).coerceIn(0f, 20f)
                    Row(
                        modifier = Modifier.fillMaxWidth().padding(top = 6.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(12.dp),
                    ) {
                        Box(contentAlignment = Alignment.Center, modifier = Modifier.size(56.dp)) {
                            CircularWavyProgressIndicator(
                                progress = { leftSec / 20f },
                                modifier = Modifier.size(56.dp),
                                color = c.primary,
                            )
                            Text("${leftSec.roundToInt()}с", style = MaterialTheme.typography.labelLarge.emphasized().tabular())
                        }
                        Column(modifier = Modifier.weight(1f)) {
                            Text("Замена батареек 18650", style = MaterialTheme.typography.titleSmall.emphasized())
                            Text("Ионистор держит память и ключи", style = MaterialTheme.typography.bodySmall)
                        }
                        TextButton(onClick = { vm.stopBatterySwapTimer() }) { Text("Готово") }
                    }
                }
            }

            // Agreed Range Control (POST /api/radio range=near|far + range_state)
            ConcentricCard(containerColor = c.surfaceContainer) {
                Text("Дальность радиосвязи", style = MaterialTheme.typography.titleMedium.emphasized())
                val rangeNow = HumanCopy.rangeLabel(state?.range)
                val rangeStateNow = HumanCopy.rangeStateLabel(state?.rangeState)
                Text(
                    text = "Текущий режим: $rangeNow · статус: $rangeStateNow. Рации договариваются о смене дальности по защищённому каналу.",
                    style = MaterialTheme.typography.bodySmall,
                    color = c.onSurfaceVariant,
                )
                ExpressiveConnectedGroup(
                    options = listOf(false to "Обычная", true to "Дальняя"),
                    selected = if (state?.range == "far") (true to "Дальняя") else (false to "Обычная"),
                    labelOf = { it.second },
                    onSelect = { vm.setRadioRange(it.first) },
                )
            }

            // 1-Tap Mission Presets Card (UI / alerts only, never changes RF range)
            ConcentricCard(containerColor = c.surfaceContainer) {
                Text("Быстрые профили оформления", style = MaterialTheme.typography.titleMedium.emphasized())
                Text(
                    text = ui.activePreset.subtitle,
                    style = MaterialTheme.typography.bodySmall,
                    color = c.onSurfaceVariant,
                )
                ExpressiveConnectedGroup(
                    options = MissionPreset.entries,
                    selected = ui.activePreset,
                    labelOf = { it.title },
                    onSelect = { vm.applyMissionPreset(it) },
                )
            }

            // Profile, Contacts, Chat Wallpapers & Storage / About
            val ownProfile = remember(ui.prefs, state?.node) { vm.ownProfile() }
            val defaultWp = remember(ui.prefs.defaultWallpaperSpec) { ChatWallpaperSpec.decode(ui.prefs.defaultWallpaperSpec) }
            SegmentedSettingsGroup(
                title = "Профиль, контакты и оформление чатов",
                items = listOf(
                    { shape ->
                        ExpressiveSettingsRow(
                            icon = CyberLinkIcons.Person,
                            title = "Мой профиль",
                            subtitle = "${ownProfile.nickname} · ${if (ownProfile.username.isNotBlank()) "@${ownProfile.username}" else ownProfile.publicId.ifBlank { HumanCopy.NO_DATA }}",
                            shape = shape,
                            onClick = { showProfileSheet = true },
                        )
                    },
                    { shape ->
                        ExpressiveSettingsRow(
                            icon = CyberLinkIcons.Contacts,
                            title = "Контакты и проверка ключей",
                            subtitle = "Отпечаток подключённой рации и локальные заметки",
                            shape = shape,
                            onClick = { showContactsSheet = true },
                        )
                    },
                    { shape ->
                        ExpressiveSettingsRow(
                            icon = CyberLinkIcons.Wallpaper,
                            title = "Обои чатов по умолчанию",
                            subtitle = "Сейчас: ${WallpaperCatalog.titleFor(defaultWp)} · фото, градиенты и узоры",
                            shape = shape,
                            onClick = { showDefaultWallpaperSheet = true },
                        )
                    },
                    { shape ->
                        ExpressiveSettingsRow(
                            icon = CyberLinkIcons.Info,
                            title = "Автоблокировка, хранилище и О приложении",
                            subtitle = "Блокировка: ${ui.prefs.autoLockTimeout.label} · Cyber-Link 433",
                            shape = shape,
                            onClick = { showStorageAboutSheet = true },
                        )
                    },
                ),
            )

            // Connection & Transport Section (Wi-Fi radio + Simulator stand only; no Bluetooth, no USB)
            SegmentedSettingsGroup(
                title = "Подключение к рации",
                items = listOf(
                    { shape ->
                        ExpressiveSettingsRow(
                            icon = CyberLinkIcons.Wifi,
                            title = "Wi-Fi рации",
                            subtitle = "${ui.prefs.wifiHost} · прямой доступ без интернета",
                            shape = shape,
                            onClick = { showWifiDialog = true },
                        )
                    },
                    { shape ->
                        ExpressiveSettingsRow(
                            icon = CyberLinkIcons.Flask,
                            title = "Стенд: две рации на экране",
                            subtitle = "Учебная симуляция (сообщения не уходят в эфир)",
                            shape = shape,
                            onClick = {
                                if (ui.transportKind != TransportKind.Sim) vm.switchToSimulator(1)
                                onOpenSimSheet()
                            },
                        )
                    },
                ),
            )

            // Material You & M3 Expressive Theme Studio
            ConcentricCard(containerColor = c.surfaceContainer) {
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                    Icon(CyberLinkIcons.Palette, contentDescription = null, tint = c.primary)
                    Column {
                        Text("Material You и палитра", style = MaterialTheme.typography.titleMedium.emphasized())
                        Text(
                            text = if (supportsMaterialYouWallpaper) "Поддерживаются живые цвета обоев Android 12+"
                            else "Выберите тональную палитру M3",
                            style = MaterialTheme.typography.bodySmall,
                            color = c.onSurfaceVariant,
                        )
                    }
                }

                ThemeSeed.entries.chunked(2).forEach { pair ->
                    Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        pair.forEach { seed ->
                            val enabled = seed != ThemeSeed.Dynamic || supportsMaterialYouWallpaper
                            ThemePaletteSwatchCard(
                                seed = seed,
                                selected = ui.prefs.themeSeed == seed,
                                dark = darkPreview || seed == ThemeSeed.NightVisionPnv,
                                enabled = enabled,
                                onClick = { vm.setThemeSeed(seed) },
                                modifier = Modifier.weight(1f).testTag("theme_${seed.key}"),
                            )
                        }
                    }
                }

                if (ui.prefs.themeSeed != ThemeSeed.NightVisionPnv) {
                    ExpressiveConnectedGroup(
                        options = DarkPreference.entries,
                        selected = ui.prefs.darkPref,
                        labelOf = { it.label },
                        onSelect = { vm.setDarkPreference(it) },
                    )
                } else {
                    Text(
                        text = "Ночной ПНВ держит красный спектр 0 люкс для сохранения темнового зрения.",
                        style = MaterialTheme.typography.bodySmall,
                        color = c.onSurfaceVariant,
                    )
                }

                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text("Чистый чёрный фон (AMOLED)", style = MaterialTheme.typography.bodyMedium)
                        Text("Экономит заряд экрана в тёмной теме", style = MaterialTheme.typography.bodySmall, color = c.onSurfaceVariant)
                    }
                    Switch(checked = ui.prefs.pureBlackDark, onCheckedChange = { vm.setPureBlackDark(it) })
                }

                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text("Уменьшить движение", style = MaterialTheme.typography.bodyMedium)
                        Text("Заменяет пружины на плавное затухание", style = MaterialTheme.typography.bodySmall, color = c.onSurfaceVariant)
                    }
                    Switch(checked = ui.prefs.reducedMotion, onCheckedChange = { vm.setReducedMotion(it) })
                }

                Text("Шрифт интерфейса", style = MaterialTheme.typography.titleSmall.emphasized())
                ExpressiveConnectedGroup(
                    options = AppFontChoice.entries,
                    selected = ui.prefs.fontChoice,
                    labelOf = { it.label },
                    onSelect = { vm.setFontChoice(it) },
                )

                Column(modifier = Modifier.fillMaxWidth()) {
                    Row(modifier = Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                        Text("Масштаб текста", style = MaterialTheme.typography.bodyMedium, modifier = Modifier.weight(1f))
                        Text(
                            text = "${ui.prefs.textScalePct}%",
                            style = MaterialTheme.typography.labelLarge.emphasized().tabular(),
                            color = c.primary,
                        )
                    }
                    Slider(
                        value = ui.prefs.textScalePct.toFloat(),
                        onValueChange = { vm.setTextScalePct((it / 5f).roundToInt() * 5) },
                        valueRange = 85f..135f,
                        steps = 9,
                    )
                }

                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text("Компактный список", style = MaterialTheme.typography.bodyMedium)
                        Text("Больше чатов на одном экране", style = MaterialTheme.typography.bodySmall, color = c.onSurfaceVariant)
                    }
                    Switch(checked = ui.prefs.compactDensity, onCheckedChange = { vm.setCompactDensity(it) })
                }

                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text("Крупные кнопки", style = MaterialTheme.typography.bodyMedium)
                        Text("Увеличенные области нажатия в перчатках", style = MaterialTheme.typography.bodySmall, color = c.onSurfaceVariant)
                    }
                    Switch(checked = ui.prefs.largeTargets, onCheckedChange = { vm.setLargeTargets(it) })
                }

                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text("Высокий контраст", style = MaterialTheme.typography.bodyMedium)
                        Text("Усиленный текст и контуры при ярком солнце", style = MaterialTheme.typography.bodySmall, color = c.onSurfaceVariant)
                    }
                    Switch(checked = ui.prefs.highContrast, onCheckedChange = { vm.setHighContrast(it) })
                }
            }

            // Radio Controls & Simple/Pro Mode Switch
            SegmentedSettingsGroup(
                title = "Управление и режимы",
                items = listOf(
                    { shape ->
                        ExpressiveSettingsRow(
                            icon = CyberLinkIcons.Bell,
                            title = "Тихий режим",
                            subtitle = "Без писка и подсветки, только вибрация",
                            shape = shape,
                            trailing = {
                                Switch(checked = state?.silent == true, onCheckedChange = { vm.setSilentMode(it) })
                            },
                        )
                    },
                    { shape ->
                        ExpressiveSettingsRow(
                            icon = CyberLinkIcons.Battery,
                            title = "Сменить батарейки",
                            subtitle = "Таймер 20 сек удержания памяти ионистором",
                            shape = shape,
                            onClick = { vm.startBatterySwapTimer() },
                        )
                    },
                    { shape ->
                        ExpressiveSettingsRow(
                            icon = CyberLinkIcons.Link,
                            title = "Подружить рации заново",
                            subtitle = "Если сменили вторую рацию",
                            shape = shape,
                            onClick = { vm.startPairing("prox") },
                        )
                    },
                    { shape ->
                        ExpressiveSettingsRow(
                            icon = CyberLinkIcons.Lock,
                            title = "Заблокировать",
                            subtitle = "Блокирует рацию (/api/lock) и очищает локальную переписку",
                            shape = shape,
                            onClick = { vm.lockSessionNow() },
                        )
                    },
                    { shape ->
                        ExpressiveSettingsRow(
                            icon = CyberLinkIcons.Chip,
                            title = "Инженерный режим",
                            subtitle = "Цифры радиоканала, автостенд, консоль и криптосейф",
                            shape = shape,
                            trailing = {
                                Switch(
                                    checked = ui.prefs.isProMode,
                                    onCheckedChange = { vm.setProMode(it) },
                                    modifier = Modifier.testTag("pro_mode_switch"),
                                )
                            },
                        )
                    },
                ),
            )

            // Pro Engineering Suite (honest labs only) & Channel Passport
            if (ui.prefs.isProMode) {
                SegmentedSettingsGroup(
                    title = "Инженерные инструменты",
                    items = listOf(
                        { shape ->
                            ExpressiveSettingsRow(
                                icon = CyberLinkIcons.Lab,
                                title = "Радиолаборатория Сириус",
                                subtitle = "Автостенд (/api/bench) и расчётный бюджет SX1268",
                                shape = shape,
                                onClick = { onOpenLab(ProLabPage.RfLab) },
                            )
                        },
                        { shape ->
                            ExpressiveSettingsRow(
                                icon = CyberLinkIcons.Terminal,
                                title = "Консоль рации CLI",
                                subtitle = "Команды /status, /range, /tamper, /gps",
                                shape = shape,
                                onClick = { onOpenLab(ProLabPage.CliLab) },
                            )
                        },
                        { shape ->
                            ExpressiveSettingsRow(
                                icon = CyberLinkIcons.Shield,
                                title = "Монитор кокона и Криптосейф",
                                subtitle = "Датчики кокона, тест вибро и ZEROIZE",
                                shape = shape,
                                danger = true,
                                onClick = { onOpenLab(ProLabPage.Security) },
                            )
                        },
                    ),
                )

                if (state != null) {
                    ChannelPassportCard(state = state)
                }
            }

            Spacer(Modifier.height(24.dp))
        }
    }

    if (showProfileSheet) {
        OwnProfileSheet(ui = ui, vm = vm, onDismiss = { showProfileSheet = false })
    }

    if (showContactsSheet) {
        ContactsBookSheet(
            ui = ui,
            vm = vm,
            onOpenDirectChat = onOpenDirectChat,
            onDismiss = { showContactsSheet = false },
        )
    }

    if (showDefaultWallpaperSheet) {
        WallpaperStudioSheet(
            conversationKey = null,
            currentSpec = ChatWallpaperSpec.decode(ui.prefs.defaultWallpaperSpec),
            onApply = { vm.setDefaultWallpaper(it) },
            onReset = { vm.setDefaultWallpaper(ChatWallpaperSpec.DefaultTopo) },
            onDismiss = { showDefaultWallpaperSheet = false },
        )
    }

    if (showStorageAboutSheet) {
        StorageAndAboutSheet(ui = ui, vm = vm, onDismiss = { showStorageAboutSheet = false })
    }

    if (showWifiDialog) {
        AlertDialog(
            onDismissRequest = { showWifiDialog = false },
            containerColor = c.surfaceContainerHigh,
            shape = RoundedCornerShape(ExpressiveCorner.ExtraLarge),
            icon = { Icon(CyberLinkIcons.Wifi, contentDescription = null, tint = c.secondary) },
            title = { Text("Подключение по Wi-Fi", style = MaterialTheme.typography.headlineSmall) },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                    Text(
                        "Включите на рации «Wi-Fi чат», подключите телефон к её сети и подтвердите адрес.",
                        style = MaterialTheme.typography.bodyMedium,
                        color = c.onSurfaceVariant,
                    )
                    OutlinedTextField(
                        value = wifiDraft,
                        onValueChange = { wifiDraft = it },
                        singleLine = true,
                        label = { Text("Адрес рации") },
                        modifier = Modifier.fillMaxWidth(),
                    )
                }
            },
            dismissButton = { TextButton(onClick = { showWifiDialog = false }) { Text("Отмена") } },
            confirmButton = {
                ExpressiveMorphButton(onClick = {
                    showWifiDialog = false
                    vm.switchToWifi(wifiDraft)
                }) { Text("Подключиться") }
            },
        )
    }
}

@Composable
private fun ChannelPassportCard(state: NodeState) {
    val c = MaterialTheme.colorScheme
    val nodeStr = if (state.node != null && state.peer != null) "#${state.node} ⇄ #${state.peer}"
    else state.node?.let { "#$it" } ?: HumanCopy.NO_DATA
    val antStr = when (state.antennaOn) {
        true -> "ВКЛ"
        false -> "ВЫКЛ"
        null -> HumanCopy.NO_DATA
    }
    val batStr = when {
        state.batPresent == false -> "Питание от провода"
        state.batPct != null -> "${state.batPct}%${state.batMv?.let { " · $it мВ" }.orEmpty()}"
        else -> HumanCopy.NO_DATA
    }
    val tamperStr = when {
        state.tamperText != null && state.tamperMv != null -> "${state.tamperText} (${state.tamperMv} мВ)"
        state.tamperText != null -> state.tamperText
        state.tamperMv != null -> "${state.tamperMv} мВ"
        else -> HumanCopy.NO_DATA
    }
    val lastRxStr = state.lastRxS?.let { "$it с назад" } ?: HumanCopy.NO_DATA
    val rows = listOf(
        "Узел" to nodeStr,
        "Vault" to state.vault.wireName,
        "E2EE" to if (state.e2ee) "AES-256-CCM" else "нет",
        "Отпечаток" to (state.peerFp ?: HumanCopy.NO_DATA),
        "Radio Pod" to (state.pod?.let { p -> state.mtu?.let { "$p (MTU $it Б)" } ?: p } ?: HumanCopy.NO_DATA),
        "MTS-202" to antStr,
        "Дальность" to "${HumanCopy.rangeLabel(state.range)} (${HumanCopy.rangeStateLabel(state.rangeState)})",
        "Маяк SOS" to if (state.sos) "АКТИВЕН (${state.sosSent})" else "выкл",
        "Последний RX" to lastRxStr,
        "RSSI / SNR" to "${state.rssi?.let { "$it dBm" } ?: HumanCopy.NO_DATA} / ${state.snr?.let { "$it dB" } ?: HumanCopy.NO_DATA}",
        "АКБ" to batStr,
        "Кокон" to tamperStr,
    )
    ConcentricCard(containerColor = c.surfaceContainer) {
        Text("Паспорт радиоканала", style = MaterialTheme.typography.titleMedium.emphasized())
        rows.forEach { (k, v) ->
            Row(modifier = Modifier.fillMaxWidth()) {
                Text(k, style = MaterialTheme.typography.bodySmall, color = c.onSurfaceVariant, modifier = Modifier.weight(1f))
                Text(v, style = MaterialTheme.typography.labelMedium.copy(fontFamily = FontFamily.Monospace).tabular(), color = c.onSurface)
            }
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class, ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun ProLabDetailScreen(
    page: ProLabPage,
    ui: RadioUiState,
    vm: CyberLinkViewModel,
    onBack: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val c = MaterialTheme.colorScheme
    val state = ui.nodeState

    Column(modifier = modifier.fillMaxSize().background(c.surface)) {
        TopAppBar(
            colors = TopAppBarDefaults.topAppBarColors(containerColor = c.surfaceContainerLow),
            navigationIcon = {
                IconButton(onClick = onBack, modifier = Modifier.minimumInteractiveComponentSize()) {
                    Icon(CyberLinkIcons.Back, contentDescription = "Назад")
                }
            },
            title = { Text(page.title, style = MaterialTheme.typography.titleLarge.emphasized(), maxLines = 1, overflow = TextOverflow.Ellipsis) },
        )

        if (state == null) {
            Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) { LoadingIndicator() }
            return
        }

        Column(
            modifier = Modifier
                .weight(1f)
                .verticalScroll(rememberScrollState())
                .padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(16.dp),
        ) {
            when (page) {
                ProLabPage.RfLab -> RfLabContent(ui = ui, state = state, vm = vm)
                ProLabPage.CliLab -> CliLabContent(ui = ui, vm = vm)
                ProLabPage.Security -> SecurityLabContent(ui = ui, state = state, vm = vm)
                ProLabPage.None -> Unit
            }
            Spacer(Modifier.height(24.dp))
        }
    }
}

@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
private fun RfLabContent(ui: RadioUiState, state: NodeState, vm: CyberLinkViewModel) {
    val c = MaterialTheme.colorScheme
    val ctx = LocalContext.current
    var count by remember { mutableIntStateOf(40) }
    var sf by remember { mutableIntStateOf((state.sf ?: 7).coerceIn(7, 11)) }
    val bench = state.bench

    ConcentricCard(containerColor = c.surfaceContainer) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text("Автостенд Сириус", style = MaterialTheme.typography.titleMedium.emphasized(), modifier = Modifier.weight(1f))
            if (bench?.running == true) LoadingIndicator(modifier = Modifier.size(28.dp))
        }
        ExpressiveConnectedGroup(
            options = listOf(20, 40, 100),
            selected = count,
            labelOf = { "$it пак." },
            onSelect = { count = it },
        )
        ExpressiveConnectedGroup(
            options = listOf(7, 9, 11),
            selected = sf,
            labelOf = { "SF$it" },
            onSelect = { sf = it },
        )
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            ExpressiveMorphButton(
                onClick = { vm.runBench(count = count, bytes = 32, sf = sf) },
                size = ExpressiveButtonSize.Medium,
                modifier = Modifier.weight(1f),
            ) {
                Text("Запустить $count-Packet Benchmark")
            }
            if (bench != null && bench.rows.isNotEmpty()) {
                ExpressiveMorphButton(
                    onClick = {
                        val csv = RfLabMath.benchCsv(bench.rows, "SF${bench.sf}; bytes=${bench.bytes}")
                        val intent = Intent(Intent.ACTION_SEND).apply {
                            type = "text/csv"
                            putExtra(Intent.EXTRA_SUBJECT, "Cyber-Link 433 Bench CSV")
                            putExtra(Intent.EXTRA_TEXT, csv)
                        }
                        runCatching { ctx.startActivity(Intent.createChooser(intent, "Экспорт CSV")) }
                    },
                    tonal = true,
                    size = ExpressiveButtonSize.Medium,
                ) {
                    Icon(CyberLinkIcons.Share, contentDescription = "Экспорт CSV")
                }
            }
        }

        if (bench != null) {
            val prog = if (bench.total > 0) bench.rows.size.toFloat() / bench.total else 0f
            LinearWavyProgressIndicator(progress = { prog.coerceIn(0f, 1f) }, modifier = Modifier.fillMaxWidth())
            val stats = RfLabMath.benchStats(bench.rows, bench.elapsedMs)
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                ProMetricTile("PDR", String.format(Locale.US, "%.1f%%", stats.pdrPct), Modifier.weight(1f))
                ProMetricTile("MED RTT", "${stats.medianRttMs.roundToInt()} мс", Modifier.weight(1f))
                ProMetricTile("P95 RTT", "${stats.p95RttMs.roundToInt()} мс", Modifier.weight(1f))
            }
            val rtts = bench.rows.map { if (it.delivered && it.rttMs.isFinite()) it.rttMs else Double.NaN }
            SparklineChart(title = "RTT, мс", values = rtts, lineColor = c.primary)
        }
    }

    ConcentricCard(containerColor = c.surfaceContainer) {
        val hist = ui.spectrumHistory
        val cleanIdx = RfLabMath.pickCleanChannel(hist)
        val floorDb = hist.firstOrNull()?.let { RfLabMath.noiseFloor(it) }
        Text("Спектр LPD 433.075–434.775 МГц (69 каналов)", style = MaterialTheme.typography.titleMedium.emphasized())
        if (hist.isEmpty()) {
            Text(
                text = "Спектр от рации: ${HumanCopy.NO_DATA}",
                style = MaterialTheme.typography.bodySmall,
                color = c.onSurfaceVariant,
            )
        } else {
            Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                ProMetricTile("ШУМ. ПОЛКА", floorDb?.let { String.format(Locale.US, "%.1f дБм", it) } ?: HumanCopy.NO_DATA, Modifier.weight(1f))
                ProMetricTile(
                    "ЧИСТЫЙ КАНАЛ",
                    if (cleanIdx in RfLabMath.LPD_CHANNELS.indices) "${RfLabMath.LPD_CHANNELS[cleanIdx]} МГц" else HumanCopy.NO_DATA,
                    Modifier.weight(1f),
                )
            }
            Canvas(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(150.dp)
                    .clip(RoundedCornerShape(ExpressiveCorner.Medium))
                    .background(c.surfaceContainerLowest),
            ) {
                val rh = size.height / maxOf(hist.size, 20)
                val cw = size.width / RfLabMath.LPD_CHANNELS.size
                hist.forEachIndexed { r, row ->
                    val nf = RfLabMath.noiseFloor(row)
                    row.forEachIndexed { k, v ->
                        val alpha = ((v - nf) / 40.0).toFloat().coerceIn(0.06f, 1f)
                        drawRect(c.primary.copy(alpha = alpha), Offset(k * cw, r * rh), Size(cw, rh + 0.5f))
                    }
                }
                if (cleanIdx >= 0) {
                    drawRect(c.tertiary, Offset(cleanIdx * cw, 0f), Size(cw, size.height), style = Stroke(2f))
                }
            }
        }
    }

    ConcentricCard(containerColor = c.surfaceContainer) {
        Text("Расчётный калькулятор SX1268 (10 мВт / 125 кГц)", style = MaterialTheme.typography.titleMedium.emphasized())
        listOf(7, 9, 11).forEach { s ->
            val lb = RfLabMath.linkBudget(sf = s)
            val toa = RfLabMath.toaMs(50, s).roundToInt()
            Row(modifier = Modifier.fillMaxWidth()) {
                Text("SF$s", style = MaterialTheme.typography.labelLarge.copy(fontFamily = FontFamily.Monospace), modifier = Modifier.width(46.dp))
                Text(
                    text = String.format(Locale.US, "Sens %.1f дБм · ToA %d мс · LOS ~%.1f км", lb.sensitivityDbm, toa, lb.maxRangeKm),
                    style = MaterialTheme.typography.bodySmall.copy(fontFamily = FontFamily.Monospace).tabular(),
                    color = c.onSurfaceVariant,
                )
            }
        }
    }
}

@Composable
private fun CliLabContent(ui: RadioUiState, vm: CyberLinkViewModel) {
    val c = MaterialTheme.colorScheme
    var cmdInput by remember { mutableStateOf("") }
    val quickCmds = listOf("/status", "/range near", "/range far", "/tamper", "/gps", "/help", "/clear")

    ConcentricCard(containerColor = c.surfaceContainer) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Icon(CyberLinkIcons.Terminal, contentDescription = null, tint = c.primary)
            Column(modifier = Modifier.weight(1f)) {
                Text("Консоль рации", style = MaterialTheme.typography.titleMedium.emphasized())
                Text("Просмотр реальных данных рации и управление дальностью", style = MaterialTheme.typography.bodySmall, color = c.onSurfaceVariant)
            }
        }

        Row(
            modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            quickCmds.forEach { cmd ->
                val tag = cmd.replace("/", "").replace(" ", "_")
                AssistChip(
                    onClick = { vm.executeCliCommand(cmd) },
                    label = { Text(cmd, style = MaterialTheme.typography.labelMedium.copy(fontFamily = FontFamily.Monospace)) },
                    modifier = Modifier.testTag("cli_chip_$tag"),
                )
            }
        }

        Surface(
            shape = RoundedCornerShape(ExpressiveCorner.Large),
            color = c.surfaceContainerLowest,
            modifier = Modifier.fillMaxWidth().testTag("cli_log_box"),
        ) {
            Column(modifier = Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                ui.cliLog.takeLast(18).forEach { line ->
                    val isPrompt = line.startsWith("> ")
                    Text(
                        text = line,
                        style = MaterialTheme.typography.bodySmall.copy(fontFamily = FontFamily.Monospace).tabular(),
                        color = if (isPrompt) c.primary else c.onSurface,
                    )
                }
            }
        }

        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
            OutlinedTextField(
                value = cmdInput,
                onValueChange = { cmdInput = it.take(80) },
                singleLine = true,
                label = { Text("Команда (/status, /range far)") },
                modifier = Modifier.weight(1f).testTag("cli_input"),
            )
            ExpressiveMorphButton(
                onClick = {
                    if (cmdInput.isNotBlank()) {
                        vm.executeCliCommand(cmdInput)
                        cmdInput = ""
                    }
                },
                modifier = Modifier.testTag("cli_run_btn"),
            ) { Text("Пуск") }
        }
    }
}

@Composable
private fun SecurityLabContent(ui: RadioUiState, state: NodeState, vm: CyberLinkViewModel) {
    val c = MaterialTheme.colorScheme
    var confirmZeroize by remember { mutableStateOf(false) }
    val tMv = state.tamperMv
    val tBase = state.tamperBaseMv
    val devPct = if (tMv != null && tBase != null && tBase > 0) ((tMv - tBase) * 100.0 / tBase) else null
    val loopOhm = if (tMv != null && tMv in 1..3299) (10_000.0 * tMv / (3300.0 - tMv)).roundToInt() else null

    ConcentricCard(containerColor = c.surfaceContainer) {
        Text("Кокон и датчики корпуса", style = MaterialTheme.typography.titleMedium.emphasized())
        Text(
            text = "Статус: ${state.tamperText ?: HumanCopy.NO_DATA}",
            style = MaterialTheme.typography.bodySmall,
            color = c.onSurfaceVariant,
        )
        if (ui.tamperHistoryMv.size >= 2) {
            SparklineChart(
                title = "IO0, мВ",
                values = ui.tamperHistoryMv.map { it.toDouble() },
                lineColor = c.primary,
                fixedMin = 1200.0,
                fixedMax = 2100.0,
            )
        }
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            ProMetricTile("IO0", tMv?.let { "$it мВ" } ?: HumanCopy.NO_DATA, Modifier.weight(1f))
            ProMetricTile("ОТКЛ.", devPct?.let { String.format(Locale.US, "%+.1f%%", it) } ?: HumanCopy.NO_DATA, Modifier.weight(1f))
            ProMetricTile("R ПЕТЛИ", loopOhm?.let { "$it Ом" } ?: HumanCopy.NO_DATA, Modifier.weight(1f))
        }
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            ProMetricTile("IO1 СТОРОЖ", state.coldMv?.let { String.format(Locale.US, "%.2f В", it / 1000.0) } ?: HumanCopy.NO_DATA, Modifier.weight(1f))
            ProMetricTile("RATCHET", state.ratchet?.let { "E${it.epoch} T${it.tx} R${it.rx}" } ?: HumanCopy.NO_DATA, Modifier.weight(1f))
        }
    }

    ConcentricCard(containerColor = c.surfaceContainer) {
        val winHex = state.ratchet?.windowHex?.takeIf { it.isNotBlank() }
        Text("Окно Anti-Replay: ${winHex?.let { "0x$it" } ?: HumanCopy.NO_DATA}", style = MaterialTheme.typography.titleSmall.emphasized())
        if (winHex != null) {
            val bits = winHex.toULongOrNull(16) ?: 0UL
            Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
                for (row in 0 until 2) {
                    Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(2.dp)) {
                        for (col in 0 until 32) {
                            val idx = row * 32 + col
                            val on = ((bits shr (63 - idx)) and 1UL) == 1UL
                            Box(
                                modifier = Modifier
                                    .weight(1f)
                                    .height(10.dp)
                                    .clip(RoundedCornerShape(2.dp))
                                    .background(if (on) c.primary else c.surfaceContainerHighest),
                            )
                        }
                    }
                }
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            ExpressiveMorphButton(onClick = { vm.testHaptic() }, tonal = true, modifier = Modifier.weight(1f)) {
                Text("Тест вибро / звука")
            }
            ExpressiveMorphButton(onClick = { confirmZeroize = true }, danger = true, modifier = Modifier.weight(1f)) {
                Icon(CyberLinkIcons.Trash, contentDescription = null, modifier = Modifier.size(18.dp))
                Spacer(Modifier.width(6.dp))
                Text("ZEROIZE")
            }
        }
    }

    if (confirmZeroize) {
        AlertDialog(
            onDismissRequest = { confirmZeroize = false },
            containerColor = c.surfaceContainerHigh,
            shape = RoundedCornerShape(ExpressiveCorner.ExtraLarge),
            icon = { Icon(CyberLinkIcons.Trash, contentDescription = null, tint = c.error) },
            title = { Text("Уничтожить все ключи?", style = MaterialTheme.typography.headlineSmall) },
            text = {
                Text(
                    "Команда confirm=ZEROIZE немедленно сотрёт X25519/AES-ключи и сессию на узле. Восстановление невозможно.",
                    style = MaterialTheme.typography.bodyMedium,
                    color = c.onSurfaceVariant,
                )
            },
            dismissButton = { TextButton(onClick = { confirmZeroize = false }) { Text("Отмена") } },
            confirmButton = {
                ExpressiveMorphButton(
                    onClick = {
                        confirmZeroize = false
                        vm.executeZeroize()
                    },
                    danger = true,
                ) { Text("Стереть ключи") }
            },
        )
    }
}

@Composable
private fun SparklineChart(
    title: String,
    values: List<Double>,
    lineColor: Color,
    fixedMin: Double? = null,
    fixedMax: Double? = null,
) {
    val c = MaterialTheme.colorScheme
    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Text(title, style = MaterialTheme.typography.labelSmall, color = c.onSurfaceVariant)
        Canvas(
            modifier = Modifier
                .fillMaxWidth()
                .height(110.dp)
                .clip(RoundedCornerShape(ExpressiveCorner.Medium))
                .background(c.surfaceContainerLowest),
        ) {
            val grid = c.outlineVariant.copy(alpha = 0.4f)
            for (g in 1..3) {
                val y = size.height * g / 4f
                drawLine(grid, Offset(0f, y), Offset(size.width, y), 1f)
            }
            val valid = values.filter { it.isFinite() }
            if (valid.size < 2) return@Canvas
            val lo = fixedMin ?: (valid.minOrNull() ?: 0.0)
            val hi = fixedMax ?: maxOf(lo + 1.0, valid.maxOrNull() ?: 1.0)
            val n = maxOf(values.size, 2)
            val path = Path()
            var started = false
            values.forEachIndexed { idx, v ->
                if (!v.isFinite()) {
                    started = false
                } else {
                    val x = 8f + (size.width - 16f) * idx / (n - 1)
                    val y = 8f + (size.height - 16f) * (1f - ((v - lo) / (hi - lo)).toFloat().coerceIn(0f, 1f))
                    if (!started) { path.moveTo(x, y); started = true } else path.lineTo(x, y)
                }
            }
            drawPath(path, color = lineColor, style = Stroke(width = 3f, cap = StrokeCap.Round))
        }
    }
}
