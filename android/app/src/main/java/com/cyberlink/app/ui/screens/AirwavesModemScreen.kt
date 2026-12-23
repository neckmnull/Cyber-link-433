package com.cyberlink.app.ui.screens

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.cyberlink.app.core.DtmfAndSirenSynth
import com.cyberlink.app.core.HumanCopy
import com.cyberlink.app.core.MorseModem
import com.cyberlink.app.core.QrMatrixEncoder
import com.cyberlink.app.ui.CyberLinkViewModel
import com.cyberlink.app.ui.RadioUiState
import com.cyberlink.app.ui.theme.ConcentricCard
import com.cyberlink.app.ui.theme.CyberLinkIcons
import com.cyberlink.app.ui.theme.ExpressiveButtonSize
import com.cyberlink.app.ui.theme.ExpressiveConnectedGroup
import com.cyberlink.app.ui.theme.ExpressiveCorner
import com.cyberlink.app.ui.theme.ExpressiveMorphButton
import com.cyberlink.app.ui.theme.LocalReducedMotion
import com.cyberlink.app.ui.theme.M3TabTransitionContent
import com.cyberlink.app.ui.theme.emphasized
import com.cyberlink.app.ui.theme.tabular
import java.util.Locale
import kotlin.math.roundToInt
import kotlin.math.sin

private enum class AirwavesTab(val label: String) {
    Modem("Модем"),
    Siren("Сирена"),
    Qr("Код"),
}

private enum class QrPayloadKind(val label: String) {
    PeerKey("Ключ"),
    MyGeo("Точка"),
    Custom("Свой"),
}

@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun AirwavesModemScreen(
    ui: RadioUiState,
    vm: CyberLinkViewModel,
    modifier: Modifier = Modifier,
) {
    val c = MaterialTheme.colorScheme
    var tab by remember { mutableStateOf(AirwavesTab.Modem) }

    Column(
        modifier = modifier
            .fillMaxSize()
            .background(c.surface)
            .statusBarsPadding(),
    ) {
        Column(
            modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 10.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                Text(
                    text = if (ui.prefs.isProMode) "Эфир и Модем" else "Радиоэфир",
                    style = MaterialTheme.typography.headlineMedium.emphasized(),
                    modifier = Modifier.weight(1f),
                )
                Surface(
                    shape = CircleShape,
                    color = c.secondaryContainer,
                    contentColor = c.onSecondaryContainer,
                ) {
                    val rangeStr = ui.nodeState?.range?.let { HumanCopy.rangeLabel(it) } ?: HumanCopy.NO_DATA
                    Text(
                        text = if (ui.prefs.isProMode) "433.125 МГц · $rangeStr" else "Маяк и модем",
                        style = MaterialTheme.typography.labelMedium.emphasized().tabular(),
                        modifier = Modifier.padding(horizontal = 12.dp, vertical = 6.dp),
                    )
                }
            }

            ExpressiveConnectedGroup(
                options = AirwavesTab.entries,
                selected = tab,
                labelOf = { it.label },
                onSelect = { tab = it },
            )
        }

        M3TabTransitionContent(
            targetState = tab,
            orderOf = { it.ordinal },
            modifier = Modifier.weight(1f).fillMaxWidth(),
            label = "airwavesSubTab",
        ) { active ->
            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .verticalScroll(rememberScrollState())
                    .padding(horizontal = 16.dp, vertical = 6.dp),
                verticalArrangement = Arrangement.spacedBy(14.dp),
            ) {
                when (active) {
                    AirwavesTab.Modem -> AcousticAndOpticalSection(ui = ui, vm = vm)
                    AirwavesTab.Siren -> SirenAndDtmfSection(ui = ui, vm = vm)
                    AirwavesTab.Qr -> QrAirGapSection(ui = ui, vm = vm)
                }
                Spacer(Modifier.height(24.dp))
            }
        }
    }
}

@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
private fun AcousticAndOpticalSection(ui: RadioUiState, vm: CyberLinkViewModel) {
    val c = MaterialTheme.colorScheme
    val haptic = LocalHapticFeedback.current
    var messageText by remember { mutableStateOf("SOS") }
    var wpm by remember { mutableFloatStateOf(14f) }
    var useTorch by remember { mutableStateOf(true) }
    var useAudio by remember { mutableStateOf(true) }

    val morseStr = remember(messageText) { MorseModem.encode(messageText.ifBlank { "SOS" }) }
    val decodedManual = vm.decodedManualMorse(ui)

    val strobeBg by animateColorAsState(
        targetValue = if (ui.morseFlashOn) c.primary else c.surfaceContainerHighest,
        animationSpec = MaterialTheme.motionScheme.fastEffectsSpec(),
        label = "morseStrobe",
    )
    ConcentricCard(containerColor = c.surfaceContainer) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            Icon(CyberLinkIcons.Flashlight, contentDescription = null, tint = c.primary)
            Column(modifier = Modifier.weight(1f)) {
                Text("Световой маяк", style = MaterialTheme.typography.titleMedium.emphasized())
                Text(
                    text = "Передаёт сигнал фонариком камеры, экраном и звуком без радиоэфира",
                    style = MaterialTheme.typography.bodySmall,
                    color = c.onSurfaceVariant,
                )
            }
        }

        OutlinedTextField(
            value = messageText,
            onValueChange = { messageText = it.take(48) },
            singleLine = true,
            label = { Text("Текст маяка") },
            modifier = Modifier.fillMaxWidth().testTag("modem_text_input"),
        )

        Surface(
            shape = RoundedCornerShape(ExpressiveCorner.Large),
            color = strobeBg,
            contentColor = if (ui.morseFlashOn) c.onPrimary else c.onSurface,
            border = BorderStroke(1.dp, c.outlineVariant.copy(alpha = 0.35f)),
            modifier = Modifier.fillMaxWidth(),
        ) {
            Column(
                modifier = Modifier.fillMaxWidth().padding(14.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.spacedBy(4.dp),
            ) {
                Text(
                    text = morseStr.ifEmpty { "... --- ..." },
                    style = MaterialTheme.typography.titleMedium.copy(fontFamily = FontFamily.Monospace).emphasized(),
                    textAlign = TextAlign.Center,
                )
                Text(
                    text = if (ui.morseActive) "Идёт передача сигнала…" else "Готов к передаче · ${wpm.roundToInt()} сл/мин",
                    style = MaterialTheme.typography.labelSmall.tabular(),
                )
            }
        }

        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.weight(1f)) {
                Text("Фонарик", style = MaterialTheme.typography.bodyMedium, modifier = Modifier.weight(1f))
                Switch(checked = useTorch, onCheckedChange = { useTorch = it })
            }
            Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.weight(1f)) {
                Text("Звук", style = MaterialTheme.typography.bodyMedium, modifier = Modifier.weight(1f))
                Switch(checked = useAudio, onCheckedChange = { useAudio = it })
            }
        }

        Slider(value = wpm, onValueChange = { wpm = it }, valueRange = 8f..24f)

        Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
            ExpressiveMorphButton(
                onClick = {
                    if (ui.morseActive) vm.stopMorseBeacon()
                    else vm.startMorseBeacon(messageText, wpm.roundToInt(), useTorch, useAudio)
                },
                danger = ui.morseActive,
                size = ExpressiveButtonSize.Medium,
                modifier = Modifier.weight(1f).testTag("morse_toggle_btn"),
            ) {
                Icon(if (ui.morseActive) CyberLinkIcons.Stop else CyberLinkIcons.Flashlight, contentDescription = null, modifier = Modifier.size(20.dp))
                Spacer(Modifier.width(8.dp))
                Text(if (ui.morseActive) "Остановить маяк" else "Передать маяком")
            }
            ExpressiveMorphButton(
                onClick = {
                    messageText = "SOS"
                    vm.startMorseBeacon("SOS", 14, useTorch, useAudio)
                },
                tonal = true,
                size = ExpressiveButtonSize.Medium,
            ) {
                Text("SOS")
            }
        }
    }

    ConcentricCard(containerColor = c.surfaceContainer) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Icon(CyberLinkIcons.Pen, contentDescription = null, tint = c.secondary)
            Text("Ручной телеграф Морзе", style = MaterialTheme.typography.titleMedium.emphasized(), modifier = Modifier.weight(1f))
            FilterChip(
                selected = ui.manualMorseCyrillic,
                onClick = { vm.toggleManualMorseLanguage() },
                label = { Text(if (ui.manualMorseCyrillic) "РУС" else "LAT") },
            )
        }
        Surface(
            shape = RoundedCornerShape(ExpressiveCorner.Large),
            color = c.surfaceContainerLowest,
            border = BorderStroke(1.dp, c.outlineVariant.copy(alpha = 0.3f)),
            modifier = Modifier.fillMaxWidth(),
        ) {
            Column(modifier = Modifier.padding(12.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
                Text(
                    text = ui.manualMorseBuffer.ifEmpty { "Нажимайте · и − (например ··· −−− ···)" },
                    style = MaterialTheme.typography.bodyMedium.copy(fontFamily = FontFamily.Monospace),
                    color = c.onSurfaceVariant,
                )
                Text(
                    text = if (decodedManual.isEmpty()) "Расшифровка: —" else "Расшифровка: $decodedManual",
                    style = MaterialTheme.typography.titleMedium.emphasized(),
                    color = c.primary,
                    modifier = Modifier.testTag("morse_decoded_text"),
                )
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
            ExpressiveMorphButton(
                onClick = {
                    haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                    vm.appendManualMorse(".")
                },
                size = ExpressiveButtonSize.Medium,
                modifier = Modifier.weight(1f).testTag("morse_dot_btn"),
            ) { Text("· ТОЧКА") }
            ExpressiveMorphButton(
                onClick = {
                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                    vm.appendManualMorse("-")
                },
                tonal = true,
                size = ExpressiveButtonSize.Medium,
                modifier = Modifier.weight(1f).testTag("morse_dash_btn"),
            ) { Text("− ТИРЕ") }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth()) {
            ExpressiveMorphButton(
                onClick = { vm.appendManualMorse(" ") },
                tonal = true,
                modifier = Modifier.weight(1f).testTag("morse_space_btn"),
            ) { Text("Буква") }
            ExpressiveMorphButton(
                onClick = { vm.appendManualMorse(" / ") },
                tonal = true,
                modifier = Modifier.weight(1f),
            ) { Text("Слово") }
            TextButton(onClick = { vm.backspaceManualMorse() }) { Text("⌫") }
            TextButton(onClick = { vm.clearManualMorse() }) { Text("Сброс") }
        }
        if (decodedManual.isNotEmpty()) {
            ExpressiveMorphButton(
                onClick = {
                    vm.sendMessage(decodedManual)
                    vm.emitSnack("Телеграмма «$decodedManual» отправлена в чат")
                },
                modifier = Modifier.fillMaxWidth(),
            ) {
                Icon(CyberLinkIcons.Send, contentDescription = null, modifier = Modifier.size(18.dp))
                Spacer(Modifier.width(8.dp))
                Text("Отправить «$decodedManual» в чат")
            }
        }
    }

    ConcentricCard(containerColor = c.surfaceContainer) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            Icon(CyberLinkIcons.Audio, contentDescription = null, tint = c.tertiary)
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text = if (ui.prefs.isProMode) "Акустический модем AFSK 1200/2200 Гц" else "Звуковой модем",
                    style = MaterialTheme.typography.titleMedium.emphasized(),
                )
                Text(
                    text = "Передача пакета через динамик и проверка декодера в шуме",
                    style = MaterialTheme.typography.bodySmall,
                    color = c.onSurfaceVariant,
                )
            }
        }

        Canvas(
            modifier = Modifier
                .fillMaxWidth()
                .height(74.dp)
                .clip(RoundedCornerShape(ExpressiveCorner.Large))
                .background(c.surfaceContainerLowest),
        ) {
            val bars = if (ui.afskWavePreview.isNotEmpty()) ui.afskWavePreview else List(48) { idx ->
                (0.18f + 0.35f * kotlin.math.abs(sin(idx * 0.35))).toFloat()
            }
            val bw = size.width / bars.size
            bars.forEachIndexed { idx, amp ->
                val h = (size.height * 0.82f * amp).coerceAtLeast(6f)
                val x = idx * bw + bw * 0.2f
                val y = (size.height - h) / 2f
                drawRoundRect(
                    color = if (ui.afskTxActive) c.primary else c.tertiary.copy(alpha = 0.72f),
                    topLeft = Offset(x, y),
                    size = Size((bw * 0.6f).coerceAtLeast(2f), h),
                    cornerRadius = CornerRadius(4f, 4f),
                )
            }
        }

        if (ui.afskLastDecoded.isNotEmpty()) {
            val snrNote = ui.afskNoiseSnrDb?.let { " (шум +$it дБ)" } ?: ""
            Text(
                text = "Декодер$snrNote: «${ui.afskLastDecoded}»",
                style = MaterialTheme.typography.labelMedium,
                color = c.primary,
            )
        }

        Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
            ExpressiveMorphButton(
                onClick = { vm.transmitAfsk(messageText.ifBlank { "Я в порядке" }) },
                enabled = !ui.afskTxActive,
                size = ExpressiveButtonSize.Medium,
                modifier = Modifier.weight(1f).testTag("afsk_tx_btn"),
            ) {
                Icon(CyberLinkIcons.Audio, contentDescription = null, modifier = Modifier.size(18.dp))
                Spacer(Modifier.width(6.dp))
                Text(if (ui.afskTxActive) "Передача…" else "Звуком")
            }
            ExpressiveMorphButton(
                onClick = { vm.testAfskWithNoise(messageText.ifBlank { "Я в порядке" }, snrDb = 6.0) },
                tonal = true,
                size = ExpressiveButtonSize.Medium,
                modifier = Modifier.weight(1f).testTag("afsk_noise_test_btn"),
            ) {
                Text("Тест в шуме")
            }
        }
    }
}

@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
private fun SirenAndDtmfSection(ui: RadioUiState, vm: CyberLinkViewModel) {
    val c = MaterialTheme.colorScheme
    val haptic = LocalHapticFeedback.current
    val reduced = LocalReducedMotion.current
    val inf = rememberInfiniteTransition(label = "sirenPulse")
    val pulse by inf.animateFloat(
        initialValue = 0f,
        targetValue = 1f,
        animationSpec = infiniteRepeatable(tween(900, easing = LinearEasing), RepeatMode.Restart),
        label = "sirenRing",
    )

    ConcentricCard(containerColor = if (ui.sirenActive) c.errorContainer else c.surfaceContainer) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            Icon(
                CyberLinkIcons.Siren,
                contentDescription = null,
                tint = if (ui.sirenActive) c.error else c.primary,
                modifier = Modifier.size(26.dp),
            )
            Column(modifier = Modifier.weight(1f)) {
                Text("Спасательный свисток-сирена", style = MaterialTheme.typography.titleMedium.emphasized())
                Text(
                    text = "Пронзительный сигнал 2.8–3.1 кГц + вспышка фонарика для поиска в тумане или под завалом",
                    style = MaterialTheme.typography.bodySmall,
                    color = c.onSurfaceVariant,
                )
            }
        }

        if (ui.sirenActive && !reduced) {
            Canvas(modifier = Modifier.fillMaxWidth().height(26.dp)) {
                val alpha = (1f - pulse) * 0.7f
                drawRoundRect(
                    color = c.error.copy(alpha = alpha),
                    topLeft = Offset(size.width * (0.5f - pulse * 0.48f), 4f),
                    size = Size(size.width * pulse * 0.96f, size.height - 8f),
                    cornerRadius = CornerRadius(12f, 12f),
                )
            }
        }

        ExpressiveMorphButton(
            onClick = {
                haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                vm.toggleRescueSiren()
            },
            danger = ui.sirenActive,
            size = ExpressiveButtonSize.Medium,
            modifier = Modifier.fillMaxWidth().testTag("rescue_siren_btn"),
        ) {
            Icon(if (ui.sirenActive) CyberLinkIcons.Stop else CyberLinkIcons.Siren, contentDescription = null, modifier = Modifier.size(20.dp))
            Spacer(Modifier.width(8.dp))
            Text(if (ui.sirenActive) "Остановить сирену" else "Включить сирену спасения")
        }
    }

    ConcentricCard(containerColor = c.surfaceContainer) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Icon(CyberLinkIcons.Dialpad, contentDescription = null, tint = c.primary)
            Column(modifier = Modifier.weight(1f)) {
                Text("Тональный пульт DTMF", style = MaterialTheme.typography.titleMedium.emphasized())
                Text(
                    text = "16 стандартных двухтональных сигналов",
                    style = MaterialTheme.typography.bodySmall,
                    color = c.onSurfaceVariant,
                )
            }
        }

        Surface(
            shape = RoundedCornerShape(ExpressiveCorner.Large),
            color = c.surfaceContainerLowest,
            modifier = Modifier.fillMaxWidth(),
        ) {
            Row(
                modifier = Modifier.fillMaxWidth().padding(horizontal = 14.dp, vertical = 10.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                val lastCh = ui.lastDtmfSequence.lastOrNull()
                val freqHint = lastCh?.let { DtmfAndSirenSynth.dtmfFreqPair(it) }?.let { (lo, hi) ->
                    " (${lo.roundToInt()}+${hi.roundToInt()} Гц)"
                }.orEmpty()
                Text(
                    text = (ui.lastDtmfSequence.ifEmpty { "Нажмите клавишу…" }) + freqHint,
                    style = MaterialTheme.typography.titleMedium.copy(fontFamily = FontFamily.Monospace).tabular(),
                    color = if (ui.lastDtmfSequence.isEmpty()) c.onSurfaceVariant else c.primary,
                    modifier = Modifier.weight(1f).testTag("dtmf_display"),
                )
                if (ui.lastDtmfSequence.isNotEmpty()) {
                    TextButton(onClick = { vm.clearDtmfSequence() }) { Text("Сброс") }
                }
            }
        }

        val rows = listOf(
            listOf('1', '2', '3', 'A'),
            listOf('4', '5', '6', 'B'),
            listOf('7', '8', '9', 'C'),
            listOf('*', '0', '#', 'D'),
        )
        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            rows.forEach { row ->
                Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    row.forEach { ch ->
                        val isCmd = ch in setOf('A', 'B', 'C', 'D', '*', '#')
                        Surface(
                            onClick = {
                                haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                vm.playDtmfKey(ch)
                            },
                            shape = RoundedCornerShape(ExpressiveCorner.Large),
                            color = if (isCmd) c.secondaryContainer else c.surfaceContainerHigh,
                            contentColor = if (isCmd) c.onSecondaryContainer else c.onSurface,
                            modifier = Modifier
                                .weight(1f)
                                .heightIn(min = 52.dp)
                                .testTag("dtmf_key_$ch"),
                        ) {
                            Box(contentAlignment = Alignment.Center) {
                                Text(ch.toString(), style = MaterialTheme.typography.titleMedium.emphasized())
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun QrAirGapSection(ui: RadioUiState, vm: CyberLinkViewModel) {
    val c = MaterialTheme.colorScheme
    val state = ui.nodeState
    var kind by remember { mutableStateOf(QrPayloadKind.PeerKey) }
    var customText by remember { mutableStateOf("") }
    val me = vm.currentGps()

    val payload: String? = remember(kind, state?.waitingSas, state?.sas, state?.peerFp, state?.node, me, customText) {
        when (kind) {
            QrPayloadKind.PeerKey -> when {
                state?.waitingSas == true && state.sas.isNotEmpty() ->
                    "CL433:SAS=${state.sas}"
                !state?.peerFp.isNullOrBlank() ->
                    "CL433:FP=${state!!.peerFp}"
                else -> null
            }
            QrPayloadKind.MyGeo -> me?.let { String.format(Locale.US, "geo:%.5f,%.5f", it.lat, it.lon) }
            QrPayloadKind.Custom -> customText.trim().ifEmpty { null }
        }
    }
    val matrix = remember(payload) { payload?.let { QrMatrixEncoder.encode(it) } }

    ConcentricCard(containerColor = c.surfaceContainer) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            Icon(CyberLinkIcons.QrCode, contentDescription = null, tint = c.primary)
            Column(modifier = Modifier.weight(1f)) {
                Text("Код на экране", style = MaterialTheme.typography.titleMedium.emphasized())
                Text(
                    text = "Покажите камере второго телефона для обмена без сети",
                    style = MaterialTheme.typography.bodySmall,
                    color = c.onSurfaceVariant,
                )
            }
        }

        Row(horizontalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.fillMaxWidth()) {
            QrPayloadKind.entries.forEach { k ->
                FilterChip(
                    selected = kind == k,
                    onClick = { kind = k },
                    label = { Text(k.label, maxLines = 1) },
                    modifier = Modifier.weight(1f).testTag("qr_kind_${k.name.lowercase()}"),
                )
            }
        }

        AnimatedVisibility(visible = kind == QrPayloadKind.Custom) {
            OutlinedTextField(
                value = customText,
                onValueChange = { customText = it.take(80) },
                singleLine = true,
                label = { Text("Свой текст для кода") },
                modifier = Modifier.fillMaxWidth().testTag("qr_custom_input"),
            )
        }

        if (matrix != null && payload != null) {
            Box(modifier = Modifier.fillMaxWidth(), contentAlignment = Alignment.Center) {
                Surface(
                    shape = RoundedCornerShape(ExpressiveCorner.LargeIncreased),
                    color = Color.White,
                    border = BorderStroke(1.dp, c.outlineVariant.copy(alpha = 0.4f)),
                    modifier = Modifier.size(236.dp).testTag("qr_matrix_card"),
                ) {
                    Canvas(modifier = Modifier.fillMaxSize().padding(18.dp)) {
                        val n = matrix.size
                        val cell = size.minDimension / n.toFloat()
                        val dotR = CornerRadius(cell * 0.28f, cell * 0.28f)
                        val dark = Color(0xFF101418)
                        for (r in 0 until n) {
                            for (col in 0 until n) {
                                if (matrix[r][col]) {
                                    drawRoundRect(
                                        color = dark,
                                        topLeft = Offset(col * cell, r * cell),
                                        size = Size(cell + 0.5f, cell + 0.5f),
                                        cornerRadius = dotR,
                                    )
                                }
                            }
                        }
                    }
                }
            }
            Text(
                text = if (ui.prefs.isProMode) "$payload · ISO 18004 (${matrix.size}×${matrix.size})" else when (kind) {
                    QrPayloadKind.PeerKey -> if (state?.waitingSas == true) "Код сверки: ${state.sas}" else "Отпечаток: ${state?.peerFp}"
                    QrPayloadKind.MyGeo -> "Точка на карте готова для сканирования"
                    QrPayloadKind.Custom -> "Свой код готов (${payload.length} симв.)"
                },
                style = MaterialTheme.typography.labelMedium.copy(
                    fontFamily = if (ui.prefs.isProMode) FontFamily.Monospace else FontFamily.SansSerif,
                ).tabular(),
                color = c.onSurfaceVariant,
                textAlign = TextAlign.Center,
                modifier = Modifier.fillMaxWidth(),
            )
        } else {
            Text(
                text = when (kind) {
                    QrPayloadKind.PeerKey -> "Ключ / отпечаток: ${HumanCopy.NO_DATA}"
                    QrPayloadKind.MyGeo -> "Координаты GPS: ${HumanCopy.NO_DATA}"
                    QrPayloadKind.Custom -> "Введите текст для создания кода"
                },
                style = MaterialTheme.typography.bodyMedium,
                color = c.onSurfaceVariant,
                textAlign = TextAlign.Center,
                modifier = Modifier.fillMaxWidth().padding(vertical = 24.dp),
            )
        }
    }
}
