package com.cyberlink.app.ui.screens

import android.content.Intent
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.Spring
import androidx.compose.animation.core.animateDpAsState
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.spring
import androidx.compose.animation.core.tween
import androidx.compose.animation.expandVertically
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.scaleIn
import androidx.compose.animation.shrinkVertically
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LinearWavyProgressIndicator
import androidx.compose.material3.LoadingIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.material3.minimumInteractiveComponentSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.onClick
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import com.cyberlink.app.core.ChatChannel
import com.cyberlink.app.core.ClRuCodec
import com.cyberlink.app.core.GpsPoint
import com.cyberlink.app.core.HumanCopy
import com.cyberlink.app.core.MissionPreset
import com.cyberlink.app.core.MsgStatus
import com.cyberlink.app.core.NodeState
import com.cyberlink.app.core.OutboxItem
import com.cyberlink.app.core.RadioMessage
import com.cyberlink.app.core.RfLabMath
import com.cyberlink.app.core.TransportKind
import com.cyberlink.app.core.VaultState
import com.cyberlink.app.ui.CyberLinkViewModel
import com.cyberlink.app.ui.RadioUiState
import com.cyberlink.app.ui.theme.AnimatedDeliveryTick
import com.cyberlink.app.ui.theme.ConcentricCard
import com.cyberlink.app.ui.theme.CyberLinkIcons
import com.cyberlink.app.ui.theme.ExpressiveButtonSize
import com.cyberlink.app.ui.theme.ExpressiveConnectedGroup
import com.cyberlink.app.ui.theme.ExpressiveCorner
import com.cyberlink.app.ui.theme.ExpressiveMorphButton
import com.cyberlink.app.ui.theme.HeroExpressiveScope
import com.cyberlink.app.ui.theme.LocalCompactDensity
import com.cyberlink.app.ui.theme.LocalLargeTargets
import com.cyberlink.app.ui.theme.LocalReducedMotion
import com.cyberlink.app.ui.theme.M3EmphasizedDecelerate
import com.cyberlink.app.ui.theme.PeerAvatar
import com.cyberlink.app.ui.theme.SasIdenticonView
import com.cyberlink.app.ui.theme.emphasized
import com.cyberlink.app.ui.theme.segmentedRowShape
import com.cyberlink.app.ui.theme.tabular
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlin.math.abs
import kotlin.math.roundToInt
import kotlin.math.sin

private enum class ChatFolder(val label: String) {
    All("Все"),
    Direct("Личные"),
    Groups("Группы"),
    Queue("В очереди"),
}

private fun initialsOf(name: String): String =
    name.trim().split(Regex("\\s+")).filter { it.isNotEmpty() }
        .take(2).joinToString("") { it.first().uppercase() }.ifEmpty { "?" }

private fun formatHhMm(ms: Long): String =
    SimpleDateFormat("HH:mm", Locale.getDefault()).format(Date(ms))

private data class ChannelPreview(
    val id: String,
    val channel: ChatChannel?,
    val customChannelId: String?,
    val isGroup: Boolean,
    val title: String,
    val initials: String,
    val seedIndex: Int,
    val preview: String,
    val lastTimeMs: Long?,
    val unread: Int,
    val lastMsg: RadioMessage?,
    val hasOutbox: Boolean,
)

@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun ChatListPane(
    ui: RadioUiState,
    vm: CyberLinkViewModel,
    selectedChatOpen: Boolean,
    onOpenChannel: (ChatChannel) -> Unit,
    onOpenCustomChannel: (String) -> Unit = {},
    onOpenSimSheet: () -> Unit,
    onOpenRadioSettings: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val c = MaterialTheme.colorScheme
    val compact = LocalCompactDensity.current
    val largeTargets = LocalLargeTargets.current
    val state = ui.nodeState
    val isSim = ui.transportKind == TransportKind.Sim
    val ownProfile = remember(ui.prefs, state?.node) { vm.ownProfile() }
    var query by remember { mutableStateOf("") }
    var folder by remember { mutableStateOf(ChatFolder.All) }
    var showCreateChannel by remember { mutableStateOf(false) }
    var showOwnProfile by remember { mutableStateOf(false) }
    var showContactsBook by remember { mutableStateOf(false) }

    Column(
        modifier = modifier
            .fillMaxSize()
            .background(c.surface)
            .statusBarsPadding(),
    ) {
        // M3E AppBarWithSearch style pill header (profile avatar + search pill + contacts + new channel)
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 14.dp, vertical = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Box(
                modifier = Modifier
                    .clip(CircleShape)
                    .clickable { showOwnProfile = true }
                    .testTag("open_own_profile_btn"),
            ) {
                LocalPhotoOrMorphAvatar(
                    initials = ownProfile.initials,
                    avatarPath = ownProfile.avatarPath,
                    seedIndex = 0,
                    size = if (largeTargets) 50.dp else 44.dp,
                    active = true,
                )
            }
            Surface(
                modifier = Modifier
                    .weight(1f)
                    .height(if (largeTargets) 54.dp else 50.dp),
                shape = CircleShape,
                color = c.surfaceContainerHigh,
                border = BorderStroke(1.dp, c.outlineVariant.copy(alpha = 0.28f)),
            ) {
                Row(
                    modifier = Modifier
                        .fillMaxSize()
                        .padding(horizontal = 14.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    Icon(CyberLinkIcons.Search, contentDescription = null, tint = c.onSurfaceVariant, modifier = Modifier.size(20.dp))
                    Box(modifier = Modifier.weight(1f), contentAlignment = Alignment.CenterStart) {
                        if (query.isEmpty()) {
                            Text(
                                text = "Поиск",
                                style = MaterialTheme.typography.bodyLarge,
                                color = c.onSurfaceVariant,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                        }
                        BasicTextField(
                            value = query,
                            onValueChange = { query = it },
                            singleLine = true,
                            textStyle = MaterialTheme.typography.bodyLarge.copy(color = c.onSurface),
                            cursorBrush = SolidColor(c.primary),
                            modifier = Modifier.fillMaxWidth().testTag("chat_search_input"),
                        )
                    }
                    if (query.isNotEmpty()) {
                        IconButton(onClick = { query = "" }, modifier = Modifier.size(30.dp)) {
                            Icon(CyberLinkIcons.Close, contentDescription = "Очистить поиск", tint = c.onSurfaceVariant, modifier = Modifier.size(18.dp))
                        }
                    }
                }
            }
            if (ui.transportKind == TransportKind.Sim) {
                Surface(
                    onClick = onOpenSimSheet,
                    shape = CircleShape,
                    color = c.tertiaryContainer,
                    contentColor = c.onTertiaryContainer,
                    modifier = Modifier.height(if (largeTargets) 52.dp else 46.dp).testTag("sim_stand_pill"),
                ) {
                    Row(
                        modifier = Modifier.padding(horizontal = 10.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(4.dp),
                    ) {
                        Icon(CyberLinkIcons.Flask, contentDescription = null, modifier = Modifier.size(17.dp))
                        Text("#${ui.activeSimNode}", style = MaterialTheme.typography.labelLarge.emphasized())
                    }
                }
            }
            Surface(
                onClick = { showContactsBook = true },
                shape = CircleShape,
                color = c.surfaceContainerHigh,
                contentColor = c.onSurface,
                modifier = Modifier.size(if (largeTargets) 52.dp else 46.dp).testTag("open_contacts_btn"),
            ) {
                Box(contentAlignment = Alignment.Center) {
                    Icon(CyberLinkIcons.Contacts, contentDescription = "Контакты", modifier = Modifier.size(20.dp))
                }
            }
            if (isSim) {
                Surface(
                    onClick = { showCreateChannel = true },
                    shape = CircleShape,
                    color = c.secondaryContainer,
                    contentColor = c.onSecondaryContainer,
                    modifier = Modifier.size(if (largeTargets) 52.dp else 46.dp).testTag("new_channel_btn"),
                ) {
                    Box(contentAlignment = Alignment.Center) {
                        Icon(CyberLinkIcons.Plus, contentDescription = "Новый канал", modifier = Modifier.size(21.dp))
                    }
                }
            }
        }

        // 1-tap Mission Preset bar (Лагерь · Поход · Стелс · Спасение)
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .horizontalScroll(rememberScrollState())
                .padding(horizontal = 16.dp, vertical = 2.dp),
            horizontalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            MissionPreset.entries.forEach { preset ->
                FilterChip(
                    selected = ui.activePreset == preset,
                    onClick = { vm.applyMissionPreset(preset) },
                    label = { Text(preset.title, maxLines = 1) },
                    modifier = Modifier.testTag("preset_${preset.id}"),
                )
            }
        }

        // Folder filter chips
        val queuedCount = ui.outbox.size + (state?.msgs?.count { it.status == MsgStatus.TxWait } ?: 0)
        val visibleFolders = if (isSim) ChatFolder.entries else listOf(ChatFolder.All, ChatFolder.Queue)
        if (!isSim && (folder == ChatFolder.Groups || folder == ChatFolder.Direct)) {
            folder = ChatFolder.All
        }
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .horizontalScroll(rememberScrollState())
                .padding(horizontal = 16.dp, vertical = 2.dp),
            horizontalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            visibleFolders.forEach { f ->
                val suffix = if (f == ChatFolder.Queue && queuedCount > 0) " ($queuedCount)" else ""
                FilterChip(
                    selected = folder == f,
                    onClick = { folder = f },
                    label = { Text(f.label + suffix, maxLines = 1) },
                )
            }
        }

        Spacer(Modifier.height(6.dp))

        // Main chat list or Hero Pairing Card
        Box(modifier = Modifier.weight(1f).fillMaxWidth()) {
            when {
                state == null -> {
                    Column(
                        modifier = Modifier.fillMaxSize().padding(24.dp),
                        verticalArrangement = Arrangement.Center,
                        horizontalAlignment = Alignment.CenterHorizontally,
                    ) {
                        LoadingIndicator()
                        Spacer(Modifier.height(14.dp))
                        Text(
                            text = ui.connectionError ?: "Соединение с рацией…",
                            style = MaterialTheme.typography.bodyLarge,
                            color = c.onSurfaceVariant,
                            textAlign = TextAlign.Center,
                        )
                    }
                }
                !state.e2ee -> {
                    HeroExpressiveScope {
                        Column(
                            modifier = Modifier
                                .fillMaxSize()
                                .verticalScroll(rememberScrollState())
                                .padding(horizontal = 16.dp, vertical = 12.dp),
                            verticalArrangement = Arrangement.Center,
                            horizontalAlignment = Alignment.CenterHorizontally,
                        ) {
                            ConcentricCard(
                                containerColor = c.primaryContainer,
                                contentColor = c.onPrimaryContainer,
                                borderAlpha = 0.22f,
                            ) {
                                Column(
                                    modifier = Modifier.fillMaxWidth().padding(8.dp),
                                    horizontalAlignment = Alignment.CenterHorizontally,
                                    verticalArrangement = Arrangement.spacedBy(12.dp),
                                ) {
                                    if (ui.isPairingSearch) {
                                        LoadingIndicator(modifier = Modifier.size(48.dp))
                                        Text("Ищем вторую рацию…", style = MaterialTheme.typography.headlineSmall.emphasized(), textAlign = TextAlign.Center)
                                        Text(
                                            text = "Нажмите «Подружить» на второй рации — она должна лежать рядом.",
                                            style = MaterialTheme.typography.bodyMedium,
                                            textAlign = TextAlign.Center,
                                        )
                                        TextButton(onClick = { vm.cancelPairingSearch() }) { Text("Отмена") }
                                    } else {
                                        Surface(
                                            shape = CircleShape,
                                            color = c.primary,
                                            contentColor = c.onPrimary,
                                            modifier = Modifier.size(56.dp),
                                        ) {
                                            Box(contentAlignment = Alignment.Center) {
                                                Icon(CyberLinkIcons.Lock, contentDescription = null, modifier = Modifier.size(28.dp))
                                            }
                                        }
                                        Text("Новый секретный чат", style = MaterialTheme.typography.headlineSmall.emphasized(), textAlign = TextAlign.Center)
                                        Text(
                                            text = "Положите вторую рацию рядом и нажмите «Подружить» на обеих. Это нужно сделать один раз.",
                                            style = MaterialTheme.typography.bodyMedium,
                                            textAlign = TextAlign.Center,
                                        )
                                        ExpressiveMorphButton(onClick = { vm.startPairing("prox") }, size = ExpressiveButtonSize.Medium) {
                                            Icon(CyberLinkIcons.Link, contentDescription = null, modifier = Modifier.size(22.dp))
                                            Spacer(Modifier.width(8.dp))
                                            Text("Подружить рации", style = MaterialTheme.typography.titleMedium)
                                        }
                                        if (ui.prefs.isProMode) {
                                            TextButton(onClick = { vm.startPairing("radio") }) {
                                                Text("Спарить по радио 433 МГц")
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                folder == ChatFolder.Queue && queuedCount == 0 -> {
                    EmptyStateCard(
                        icon = CyberLinkIcons.DoubleCheck,
                        title = "Очередь пуста",
                        subtitle = "Все сообщения уже доставлены собеседнику.",
                    )
                }
                else -> {
                    val peerName = vm.peerDisplayName()
                    val directLast = state.msgs.lastOrNull()
                    val directLastText = ui.outbox.lastOrNull()?.text ?: directLast?.text
                    val directUnread = state.unreadCount(ui.readRxIds)
                    val squadLast = ui.squadMsgs.lastOrNull()
                    val dropLast = ui.dropMsgs.lastOrNull()
                    val notesLast = ui.blackBoxMsgs.lastOrNull()

                    val customPreviews = ui.customChannels.mapIndexed { idx, ch ->
                        val last = ch.messages.lastOrNull()
                        ChannelPreview(
                            id = ch.id,
                            channel = null,
                            customChannelId = ch.id,
                            isGroup = ch.isGroup,
                            title = ch.title,
                            initials = "#${ch.nodeNumber}",
                            seedIndex = (idx + 1) % 4,
                            preview = last?.let { ClRuCodec.previewText(it.text) } ?: "Узел #${ch.nodeNumber} · готов",
                            lastTimeMs = last?.seenAtMs,
                            unread = 0,
                            lastMsg = last,
                            hasOutbox = false,
                        )
                    }

                    val directChannelPreview = ChannelPreview(
                        id = ChatChannel.Direct.id,
                        channel = ChatChannel.Direct,
                        customChannelId = null,
                        isGroup = false,
                        title = peerName,
                        initials = initialsOf(peerName),
                        seedIndex = 0,
                        preview = when {
                            directLastText == null -> "Секретный чат создан"
                            ui.outbox.isNotEmpty() -> "Вы: ${ClRuCodec.previewText(directLastText)}"
                            directLast?.status == MsgStatus.Rx || directLast?.status == MsgStatus.SosRx -> ClRuCodec.previewText(directLastText)
                            else -> "Вы: ${ClRuCodec.previewText(directLastText)}"
                        },
                        lastTimeMs = ui.outbox.lastOrNull()?.createdAtMs ?: directLast?.seenAtMs,
                        unread = directUnread,
                        lastMsg = directLast,
                        hasOutbox = ui.outbox.isNotEmpty(),
                    )

                    val allChannels = if (!isSim) {
                        listOf(directChannelPreview)
                    } else {
                        listOf(
                            directChannelPreview,
                            ChannelPreview(
                                id = ChatChannel.Squad.id,
                                channel = ChatChannel.Squad,
                                customChannelId = null,
                                isGroup = true,
                                title = ChatChannel.Squad.title,
                                initials = "ОС",
                                seedIndex = 1,
                                preview = squadLast?.let { ClRuCodec.previewText(it.text) } ?: ChatChannel.Squad.subtitle,
                                lastTimeMs = squadLast?.seenAtMs,
                                unread = 0,
                                lastMsg = squadLast,
                                hasOutbox = false,
                            ),
                            ChannelPreview(
                                id = ChatChannel.RepeaterDrop.id,
                                channel = ChatChannel.RepeaterDrop,
                                customChannelId = null,
                                isGroup = true,
                                title = ChatChannel.RepeaterDrop.title,
                                initials = "#7",
                                seedIndex = 2,
                                preview = dropLast?.let { ClRuCodec.previewText(it.text) } ?: ChatChannel.RepeaterDrop.subtitle,
                                lastTimeMs = dropLast?.seenAtMs,
                                unread = 0,
                                lastMsg = dropLast,
                                hasOutbox = false,
                            ),
                            ChannelPreview(
                                id = ChatChannel.BlackBox.id,
                                channel = ChatChannel.BlackBox,
                                customChannelId = null,
                                isGroup = false,
                                title = ChatChannel.BlackBox.title,
                                initials = "ЧЯ",
                                seedIndex = 3,
                                preview = notesLast?.let { ClRuCodec.previewText(it.text) } ?: ChatChannel.BlackBox.subtitle,
                                lastTimeMs = notesLast?.seenAtMs,
                                unread = 0,
                                lastMsg = notesLast,
                                hasOutbox = false,
                            ),
                        ) + customPreviews
                    }

                    val filtered = allChannels.filter { ch ->
                        val folderOk = when (folder) {
                            ChatFolder.All -> true
                            ChatFolder.Direct -> !ch.isGroup
                            ChatFolder.Groups -> ch.isGroup
                            ChatFolder.Queue -> ch.hasOutbox || ch.lastMsg?.status == MsgStatus.TxWait
                        }
                        val queryOk = query.isBlank() ||
                            ch.title.contains(query, ignoreCase = true) ||
                            ch.preview.contains(query, ignoreCase = true)
                        folderOk && queryOk
                    }

                    if (filtered.isEmpty()) {
                        EmptyStateCard(
                            icon = CyberLinkIcons.Search,
                            title = "Ничего не найдено",
                            subtitle = "Попробуйте другое слово или очистите поиск.",
                        )
                    } else {
                        LazyColumn(
                            contentPadding = PaddingValues(horizontal = 12.dp, vertical = 4.dp),
                            verticalArrangement = Arrangement.spacedBy(2.dp),
                        ) {
                            items(filtered.size, key = { filtered[it].id }) { idx ->
                                val item = filtered[idx]
                                val isSelected = selectedChatOpen && (
                                    (item.customChannelId != null && ui.activeCustomChannelId == item.customChannelId) ||
                                        (item.channel != null && ui.activeCustomChannelId == null && ui.activeChannel == item.channel)
                                    )
                                val rowBg by animateColorAsState(
                                    targetValue = if (isSelected) c.secondaryContainer else c.surfaceContainerLow,
                                    animationSpec = MaterialTheme.motionScheme.fastEffectsSpec(),
                                    label = "chatRowBg",
                                )
                                val rowFg = if (isSelected) c.onSecondaryContainer else c.onSurface
                                val rowShape = segmentedRowShape(idx, filtered.size)
                                Surface(
                                    onClick = {
                                        if (item.customChannelId != null) onOpenCustomChannel(item.customChannelId)
                                        else if (item.channel != null) onOpenChannel(item.channel)
                                    },
                                    shape = rowShape,
                                    color = rowBg,
                                    contentColor = rowFg,
                                    border = BorderStroke(1.dp, c.outlineVariant.copy(alpha = 0.2f)),
                                    modifier = Modifier
                                        .fillMaxWidth()
                                        .heightIn(min = 78.dp)
                                        .testTag("chat_channel_${item.id}")
                                        .animateItem(
                                            fadeInSpec = MaterialTheme.motionScheme.fastEffectsSpec(),
                                            placementSpec = MaterialTheme.motionScheme.defaultSpatialSpec(),
                                            fadeOutSpec = MaterialTheme.motionScheme.fastEffectsSpec(),
                                        ),
                                ) {
                                    Row(
                                        modifier = Modifier.fillMaxWidth().padding(
                                            horizontal = 14.dp,
                                            vertical = if (compact) 7.dp else if (largeTargets) 15.dp else 12.dp,
                                        ),
                                        verticalAlignment = Alignment.CenterVertically,
                                    ) {
                                        PeerAvatar(
                                            initials = item.initials,
                                            seedIndex = item.seedIndex,
                                            size = if (compact) 42.dp else if (largeTargets) 54.dp else 50.dp,
                                            active = item.unread > 0 || isSelected,
                                        )
                                        Spacer(Modifier.width(12.dp))
                                        Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
                                            Row(verticalAlignment = Alignment.CenterVertically) {
                                                Text(
                                                    text = item.title,
                                                    style = MaterialTheme.typography.titleMedium.emphasized(),
                                                    maxLines = 1,
                                                    overflow = TextOverflow.Ellipsis,
                                                    modifier = Modifier.weight(1f),
                                                )
                                                Spacer(Modifier.width(6.dp))
                                                AnimatedDeliveryTick(
                                                    outbox = item.hasOutbox,
                                                    msg = item.lastMsg,
                                                    tint = if (isSelected) rowFg else c.primary,
                                                )
                                                if (item.lastTimeMs != null) {
                                                    Spacer(Modifier.width(4.dp))
                                                    Text(
                                                        text = formatHhMm(item.lastTimeMs),
                                                        style = MaterialTheme.typography.labelSmall.tabular(),
                                                        color = if (isSelected) rowFg.copy(alpha = 0.8f) else c.onSurfaceVariant,
                                                    )
                                                }
                                            }
                                            Row(verticalAlignment = Alignment.CenterVertically) {
                                                Text(
                                                    text = item.preview,
                                                    style = MaterialTheme.typography.bodyMedium,
                                                    color = if (isSelected) rowFg.copy(alpha = 0.86f) else c.onSurfaceVariant,
                                                    maxLines = 1,
                                                    overflow = TextOverflow.Ellipsis,
                                                    modifier = Modifier.weight(1f),
                                                )
                                                if (item.unread > 0) {
                                                    Spacer(Modifier.width(8.dp))
                                                    Surface(shape = CircleShape, color = c.primary, contentColor = c.onPrimary) {
                                                        Text(
                                                            text = item.unread.toString(),
                                                            style = MaterialTheme.typography.labelSmall.emphasized().tabular(),
                                                            modifier = Modifier.padding(horizontal = 7.dp, vertical = 2.dp),
                                                        )
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Bottom live radio status strip
        Surface(
            onClick = if (ui.transportKind == TransportKind.Sim) onOpenSimSheet else onOpenRadioSettings,
            color = c.surfaceContainerLow,
            contentColor = c.onSurfaceVariant,
            border = BorderStroke(1.dp, c.outlineVariant.copy(alpha = 0.22f)),
            modifier = Modifier.fillMaxWidth().heightIn(min = 46.dp),
        ) {
            Row(
                modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 10.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                val dotColor = when {
                    ui.connectionError != null -> c.error
                    state?.antennaOn == false -> c.tertiary
                    else -> c.primary
                }
                Box(modifier = Modifier.size(9.dp).clip(CircleShape).background(dotColor))
                val batPart = if (state?.batPresent == true && state.batPct != null) " · ${state.batPct}%" else ""
                Text(
                    text = "${ui.transportLabel}$batPart · 433 МГц",
                    style = MaterialTheme.typography.labelMedium.tabular(),
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f),
                )
                Icon(CyberLinkIcons.ChevronRight, contentDescription = null, modifier = Modifier.size(18.dp))
            }
        }
    }

    if (showCreateChannel) {
        CreateChannelDialog(
            onDismiss = { showCreateChannel = false },
            onCreate = { name, node, isGroup ->
                val created = vm.createCustomChannel(name, node, isGroup)
                showCreateChannel = false
                if (created != null) onOpenCustomChannel(created.id)
            },
        )
    }

    if (showOwnProfile) {
        OwnProfileSheet(ui = ui, vm = vm, onDismiss = { showOwnProfile = false })
    }

    if (showContactsBook) {
        ContactsBookSheet(
            ui = ui,
            vm = vm,
            onOpenDirectChat = { onOpenChannel(ChatChannel.Direct) },
            onDismiss = { showContactsBook = false },
        )
    }
}

@Composable
private fun CreateChannelDialog(
    onDismiss: () -> Unit,
    onCreate: (String, Int, Boolean) -> Unit,
) {
    val c = MaterialTheme.colorScheme
    var title by remember { mutableStateOf("") }
    var nodeStr by remember { mutableStateOf("5") }
    var isGroup by remember { mutableStateOf(true) }

    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = c.surfaceContainerHigh,
        shape = RoundedCornerShape(ExpressiveCorner.ExtraLarge),
        icon = { Icon(CyberLinkIcons.Plus, contentDescription = null, tint = c.primary) },
        title = { Text("Новый канал связи", style = MaterialTheme.typography.headlineSmall) },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                OutlinedTextField(
                    value = title,
                    onValueChange = { title = it.take(28) },
                    singleLine = true,
                    label = { Text("Название (например: Лагерь-2)") },
                    modifier = Modifier.fillMaxWidth().testTag("create_channel_name_input"),
                )
                OutlinedTextField(
                    value = nodeStr,
                    onValueChange = { nodeStr = it.filter { ch -> ch.isDigit() }.take(2) },
                    singleLine = true,
                    label = { Text("Номер узла (#3..99)") },
                    modifier = Modifier.fillMaxWidth(),
                )
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    Text("Групповой канал", style = MaterialTheme.typography.bodyMedium, modifier = Modifier.weight(1f))
                    Switch(checked = isGroup, onCheckedChange = { isGroup = it })
                }
            }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Отмена") } },
        confirmButton = {
            ExpressiveMorphButton(
                onClick = { onCreate(title, nodeStr.toIntOrNull() ?: 5, isGroup) },
                enabled = title.trim().isNotEmpty(),
                modifier = Modifier.testTag("create_channel_confirm_btn"),
            ) { Text("Создать") }
        },
    )
}

@OptIn(ExperimentalMaterial3Api::class, ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun ConversationPane(
    ui: RadioUiState,
    vm: CyberLinkViewModel,
    showBackButton: Boolean,
    onBack: () -> Unit,
    onOpenFind: () -> Unit,
    onOpenSimSheet: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val c = MaterialTheme.colorScheme
    val ctx = LocalContext.current
    val clipboard = LocalClipboardManager.current
    val state = ui.nodeState
    val isSim = ui.transportKind == TransportKind.Sim
    val activeCustom = if (isSim) ui.activeCustomChannelId?.let { id -> ui.customChannels.firstOrNull { it.id == id } } else null
    val activeMsgs = vm.activeChannelMessages(ui)
    val showOutbox = activeCustom == null && (!isSim || ui.activeChannel == ChatChannel.Direct)
    val initialTotal = activeMsgs.size + if (showOutbox) ui.outbox.size else 0
    val listState = rememberLazyListState(initialFirstVisibleItemIndex = maxOf(0, initialTotal))
    var prevTotal by remember(ui.activeChannel, ui.activeCustomChannelId) { mutableIntStateOf(initialTotal) }

    var draft by remember { mutableStateOf("") }
    var showChatSearch by remember { mutableStateOf(false) }
    var chatSearchQuery by remember { mutableStateOf("") }
    var showQuickKbd by remember { mutableStateOf(false) }
    var showEmojiSheet by remember { mutableStateOf(false) }
    var showWallpaperSheet by remember { mutableStateOf(false) }
    var showAttachSheet by remember { mutableStateOf(false) }
    val channelKey = vm.activeChannelKey()
    val activeWallpaper = remember(ui.prefs.defaultWallpaperSpec, ui.prefs.channelWallpapersJson, channelKey) {
        vm.wallpaperForChannel(channelKey)
    }
    var showTtlDialog by remember { mutableStateOf(false) }
    var showSketchDialog by remember { mutableStateOf(false) }
    var showCheckInDialog by remember { mutableStateOf(false) }
    var showMedevacDialog by remember { mutableStateOf(false) }
    var showPollDialog by remember { mutableStateOf(false) }
    var showSosSheet by remember { mutableStateOf(false) }
    var showKeyDialog by remember { mutableStateOf(false) }
    var hardwareHintLever by remember { mutableStateOf<Boolean?>(null) }
    var actionMsg by remember { mutableStateOf<RadioMessage?>(null) }
    var inspectMsg by remember { mutableStateOf<RadioMessage?>(null) }
    var nowMs by remember { mutableLongStateOf(System.currentTimeMillis()) }

    LaunchedEffect(Unit) {
        while (true) {
            nowMs = System.currentTimeMillis()
            delay(1000L)
        }
    }

    LaunchedEffect(activeMsgs.size, ui.outbox.size, ui.activeChannel, ui.activeCustomChannelId) {
        if (activeCustom == null && ui.activeChannel == ChatChannel.Direct) vm.markAllRead()
        val total = activeMsgs.size + if (showOutbox) ui.outbox.size else 0
        if (total > prevTotal) {
            listState.animateScrollToItem(total)
        }
        prevTotal = total
    }

    if (state == null || (!state.e2ee && activeCustom == null && ui.activeChannel == ChatChannel.Direct)) {
        Box(modifier = modifier.fillMaxSize().background(c.surface), contentAlignment = Alignment.Center) {
            EmptyStateCard(
                icon = CyberLinkIcons.ChatOutlined,
                title = "Выберите чат",
                subtitle = "Подружите рации, чтобы начать защищённую переписку на 433 МГц.",
            )
        }
        return
    }

    val channelTitle = when {
        activeCustom != null -> activeCustom.title
        !isSim || ui.activeChannel == ChatChannel.Direct -> vm.peerDisplayName()
        else -> ui.activeChannel.title
    }
    val channelSeed = activeCustom?.nodeNumber ?: if (isSim) ui.activeChannel.ordinal else 0
    val (statusTone, statusText) = if (activeCustom != null) {
        HumanCopy.LinkTone.Good to "Стенд · узел #${activeCustom.nodeNumber}"
    } else if (isSim && ui.activeChannel != ChatChannel.Direct) {
        HumanCopy.LinkTone.Good to ui.activeChannel.subtitle
    } else if (ui.prefs.isProMode) {
        val rssiStr = state.rssi?.let { "${it} dBm" } ?: HumanCopy.NO_DATA
        val rangeStr = HumanCopy.rangeLabel(state.range)
        val prefix = if (state.antennaOn == false) "MTS-202 off" else rangeStr
        val tone = if (state.antennaOn == false) HumanCopy.LinkTone.Warn else HumanCopy.LinkTone.Good
        val txPart = state.ratchet?.let { " · #${it.tx}" }.orEmpty()
        tone to "$prefix · $rssiStr$txPart"
    } else {
        HumanCopy.peerStatus(state, ui.connectionError)
    }
    val statusColor = when (statusTone) {
        HumanCopy.LinkTone.Good -> c.primary
        HumanCopy.LinkTone.Warn -> c.tertiary
        HumanCopy.LinkTone.Bad -> c.error
    }

    val scrolled = listState.firstVisibleItemIndex > 0 || listState.firstVisibleItemScrollOffset > 0
    val topBarBg by animateColorAsState(
        targetValue = if (scrolled) c.surfaceContainer else c.surface,
        animationSpec = MaterialTheme.motionScheme.defaultEffectsSpec(),
        label = "convTopBarBg",
    )

    Column(
        modifier = modifier
            .fillMaxSize()
            .background(c.surface)
            .imePadding(),
    ) {
        // Level-0 M3 TopAppBar (handles statusBars ONCE — zero double inset, generous title width!)
        TopAppBar(
            colors = TopAppBarDefaults.topAppBarColors(containerColor = topBarBg),
            navigationIcon = {
                if (showBackButton) {
                    IconButton(onClick = onBack, modifier = Modifier.minimumInteractiveComponentSize().testTag("conv_back_btn")) {
                        Icon(CyberLinkIcons.Back, contentDescription = "Назад к чатам")
                    }
                }
            },
            title = {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    modifier = Modifier.fillMaxWidth().clickable { showKeyDialog = true },
                ) {
                    PeerAvatar(initials = initialsOf(channelTitle), seedIndex = channelSeed, size = 40.dp, active = state.antennaOn != false)
                    Spacer(Modifier.width(10.dp))
                    Column(modifier = Modifier.weight(1f)) {
                        Text(
                            text = channelTitle,
                            style = MaterialTheme.typography.titleMedium.emphasized(),
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                        )
                        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                            Box(modifier = Modifier.size(7.dp).clip(CircleShape).background(statusColor))
                            Text(
                                text = statusText,
                                style = if (ui.prefs.isProMode) MaterialTheme.typography.labelSmall.copy(fontFamily = FontFamily.Monospace).tabular()
                                else MaterialTheme.typography.bodySmall,
                                color = statusColor,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                        }
                    }
                }
            },
            actions = {
                IconButton(
                    onClick = { vm.toggleTtsAutoRead() },
                    modifier = Modifier.minimumInteractiveComponentSize().testTag("conv_tts_btn"),
                ) {
                    Icon(
                        CyberLinkIcons.VolumeUp,
                        contentDescription = "Озвучка сообщений",
                        tint = if (ui.ttsAutoRead) c.primary else c.onSurfaceVariant,
                    )
                }
                IconButton(
                    onClick = { showWallpaperSheet = true },
                    modifier = Modifier.minimumInteractiveComponentSize().testTag("conv_wallpaper_btn"),
                ) {
                    Icon(
                        CyberLinkIcons.Wallpaper,
                        contentDescription = "Обои чата",
                        tint = if (activeWallpaper.id != "topo") c.primary else c.onSurfaceVariant,
                    )
                }
                IconButton(
                    onClick = {
                        showChatSearch = !showChatSearch
                        if (!showChatSearch) chatSearchQuery = ""
                    },
                    modifier = Modifier.minimumInteractiveComponentSize().testTag("conv_search_btn"),
                ) {
                    Icon(
                        CyberLinkIcons.Search,
                        contentDescription = "Поиск в чате",
                        tint = if (showChatSearch) c.primary else c.onSurfaceVariant,
                    )
                }
                IconButton(onClick = { showKeyDialog = true }, modifier = Modifier.minimumInteractiveComponentSize()) {
                    Icon(CyberLinkIcons.Lock, contentDescription = "Ключ шифрования")
                }
            },
        )

        // Collapsible In-Chat Search bar
        AnimatedVisibility(visible = showChatSearch, enter = expandVertically() + fadeIn(), exit = shrinkVertically() + fadeOut()) {
            Surface(color = c.surfaceContainerLow, modifier = Modifier.fillMaxWidth()) {
                Row(
                    modifier = Modifier.fillMaxWidth().padding(horizontal = 14.dp, vertical = 6.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    Icon(CyberLinkIcons.Search, contentDescription = null, tint = c.onSurfaceVariant, modifier = Modifier.size(18.dp))
                    Box(modifier = Modifier.weight(1f)) {
                        if (chatSearchQuery.isEmpty()) {
                            Text("Найти в переписке…", style = MaterialTheme.typography.bodyMedium, color = c.onSurfaceVariant)
                        }
                        BasicTextField(
                            value = chatSearchQuery,
                            onValueChange = { chatSearchQuery = it },
                            singleLine = true,
                            textStyle = MaterialTheme.typography.bodyMedium.copy(color = c.onSurface),
                            cursorBrush = SolidColor(c.primary),
                            modifier = Modifier.fillMaxWidth(),
                        )
                    }
                    if (chatSearchQuery.isNotEmpty()) {
                        IconButton(onClick = { chatSearchQuery = "" }, modifier = Modifier.size(28.dp)) {
                            Icon(CyberLinkIcons.Close, contentDescription = "Очистить", modifier = Modifier.size(16.dp))
                        }
                    }
                }
            }
        }

        // Conditional pinned status bar (SOS / SOS error / battery swap / hardware attention)
        PinnedActionBar(
            ui = ui,
            state = state,
            nowMs = nowMs,
            onStopSos = { vm.stopSos() },
            onDismissSosError = { vm.dismissSosError() },
            onStopSwap = { vm.stopBatterySwapTimer() },
            onShowLeverHint = { hardwareHintLever = true },
            onShowPodHint = { hardwareHintLever = false },
        )

        // Pinned message bar if user pinned a message
        val pinnedMsg = ui.pinnedMsgId?.let { pid -> activeMsgs.firstOrNull { it.id == pid } }
        AnimatedVisibility(visible = pinnedMsg != null) {
            if (pinnedMsg != null) {
                Surface(
                    color = c.surfaceContainerLow,
                    border = BorderStroke(1.dp, c.outlineVariant.copy(alpha = 0.22f)),
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Row(
                        modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 8.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                    ) {
                        Icon(CyberLinkIcons.Bookmark, contentDescription = null, tint = c.primary, modifier = Modifier.size(16.dp))
                        Text(
                            text = ClRuCodec.previewText(pinnedMsg.text),
                            style = MaterialTheme.typography.bodySmall,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                            modifier = Modifier.weight(1f),
                        )
                        IconButton(onClick = { vm.pinMessage(null) }, modifier = Modifier.size(28.dp)) {
                            Icon(CyberLinkIcons.Close, contentDescription = "Открепить", modifier = Modifier.size(16.dp))
                        }
                    }
                }
            }
        }

        // Messages feed with bespoke subtle Caucasus topo-contour watermark
        val visibleMsgs = activeMsgs.filter { m ->
            val env = ClRuCodec.parseEnvelope(m.text)
            val alive = env.ttlSeconds == 0 || (nowMs - m.seenAtMs) <= env.ttlSeconds * 1000L
            val matchQuery = chatSearchQuery.isBlank() ||
                ClRuCodec.previewText(m.text).contains(chatSearchQuery, ignoreCase = true) ||
                m.text.contains(chatSearchQuery, ignoreCase = true)
            alive && matchQuery
        }
        WallpaperBackgroundBox(
            wallpaper = activeWallpaper,
            modifier = Modifier.weight(1f).fillMaxWidth(),
        ) {
            LazyColumn(
                state = listState,
                modifier = Modifier.fillMaxSize(),
                contentPadding = PaddingValues(horizontal = 12.dp, vertical = 10.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                item(key = "day_pill") {
                    Box(modifier = Modifier.fillMaxWidth().padding(bottom = 4.dp), contentAlignment = Alignment.Center) {
                        Surface(
                            shape = CircleShape,
                            color = c.surfaceContainerHigh,
                            contentColor = c.onSurfaceVariant,
                            border = BorderStroke(1.dp, c.outlineVariant.copy(alpha = 0.25f)),
                        ) {
                            Text(
                                text = when {
                                    activeCustom != null -> "Канал «${activeCustom.title}» · узел #${activeCustom.nodeNumber}"
                                    ui.activeChannel == ChatChannel.Direct -> "Секретный чат · 433 МГц"
                                    ui.activeChannel == ChatChannel.Squad -> "Общий канал отряда · 433 МГц"
                                    ui.activeChannel == ChatChannel.RepeaterDrop -> "Тайник на ретрансляторе #7"
                                    else -> "Локальный зашифрованный журнал"
                                },
                                style = MaterialTheme.typography.labelMedium,
                                modifier = Modifier.padding(horizontal = 12.dp, vertical = 4.dp),
                            )
                        }
                    }
                }
                items(visibleMsgs, key = { "m-${it.id}" }) { msg ->
                    Box(
                        modifier = Modifier.animateItem(
                            fadeInSpec = MaterialTheme.motionScheme.fastEffectsSpec(),
                            placementSpec = MaterialTheme.motionScheme.defaultSpatialSpec(),
                            fadeOutSpec = MaterialTheme.motionScheme.fastEffectsSpec(),
                        ),
                    ) {
                        MessageBubbleRow(
                            msg = msg,
                            isPro = ui.prefs.isProMode,
                            sf = state.sf,
                            myGps = vm.currentGps(),
                            nowMs = nowMs,
                            reactions = ui.reactions[msg.id].orEmpty(),
                            pollVotes = ui.pollVotes[msg.id].orEmpty(),
                            myPollChoice = ui.myPollChoices[msg.id],
                            onOpenFind = onOpenFind,
                            onSwipeReply = { vm.setReplyTarget(msg) },
                            onLongPress = { actionMsg = msg },
                            onVotePoll = { optIdx -> vm.voteOnPoll(msg.id, optIdx) },
                            onShareFile = { fp ->
                                val share = Intent(Intent.ACTION_SEND).apply {
                                    type = "text/plain"
                                    putExtra(Intent.EXTRA_SUBJECT, fp.fileName)
                                    putExtra(Intent.EXTRA_TEXT, fp.preview)
                                }
                                runCatching { ctx.startActivity(Intent.createChooser(share, fp.fileName)) }
                            },
                            onInspect = { if (ui.prefs.isProMode) inspectMsg = msg else actionMsg = msg },
                        )
                    }
                }
                if (showOutbox) {
                    items(ui.outbox, key = { "o-${it.localId}" }) { item ->
                        Box(
                            modifier = Modifier.animateItem(
                                fadeInSpec = MaterialTheme.motionScheme.fastEffectsSpec(),
                                placementSpec = MaterialTheme.motionScheme.defaultSpatialSpec(),
                                fadeOutSpec = MaterialTheme.motionScheme.fastEffectsSpec(),
                            ),
                        ) {
                            OutboxBubbleRow(item = item, onRetry = { vm.retryOutboxItem(item.localId) })
                        }
                    }
                }
            }
        }

        // Pro telemetry & agreed range (near / far) strip
        AnimatedVisibility(visible = ui.prefs.isProMode && (!isSim || ui.activeChannel == ChatChannel.Direct)) {
            val utf8Bytes = ClRuCodec.utf8Len(ClRuCodec.sanitizeMessageText(draft))
            val mtuLimit = state.mtu?.takeIf { it > 0 } ?: 200
            val held = ui.outbox.count { it.hold }
            val rangeStateText = HumanCopy.rangeStateLabel(state.rangeState)
            Surface(color = c.surfaceContainerLow, modifier = Modifier.fillMaxWidth()) {
                Column(
                    modifier = Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 6.dp),
                    verticalArrangement = Arrangement.spacedBy(6.dp),
                ) {
                    Text(
                        text = "UTF-8: $utf8Bytes / $mtuLimit Б · Дальность: ${HumanCopy.rangeLabel(state.range)} ($rangeStateText) · EMCON: $held",
                        style = MaterialTheme.typography.labelSmall.copy(fontFamily = FontFamily.Monospace).tabular(),
                        color = c.onSurfaceVariant,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        ExpressiveConnectedGroup(
                            options = listOf(false to "Обычная", true to "Дальняя"),
                            selected = if (state.range == "far") (true to "Дальняя") else (false to "Обычная"),
                            labelOf = { it.second },
                            onSelect = { vm.setRadioRange(it.first) },
                            modifier = Modifier.weight(1f),
                        )
                        FilterChip(selected = ui.emconHold, onClick = { vm.toggleEmcon() }, label = { Text("EMCON") })
                    }
                }
            }
        }

        // Reply preview bar
        AnimatedVisibility(visible = ui.replyToMsg != null) {
            val rMsg = ui.replyToMsg
            if (rMsg != null) {
                Surface(color = c.surfaceContainerHigh, modifier = Modifier.fillMaxWidth()) {
                    Row(
                        modifier = Modifier.fillMaxWidth().padding(horizontal = 14.dp, vertical = 8.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                    ) {
                        Icon(CyberLinkIcons.Reply, contentDescription = null, tint = c.primary, modifier = Modifier.size(18.dp))
                        Column(modifier = Modifier.weight(1f)) {
                            Text("Ответ на сообщение", style = MaterialTheme.typography.labelSmall.emphasized(), color = c.primary)
                            Text(
                                text = ClRuCodec.previewText(rMsg.text),
                                style = MaterialTheme.typography.bodySmall,
                                color = c.onSurfaceVariant,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                        }
                        IconButton(onClick = { vm.setReplyTarget(null) }, modifier = Modifier.size(32.dp)) {
                            Icon(CyberLinkIcons.Close, contentDescription = "Отменить ответ", modifier = Modifier.size(18.dp))
                        }
                    }
                }
            }
        }

        // Collapsible Telegram-style ReplyKeyboard quick phrases
        AnimatedVisibility(
            visible = showQuickKbd,
            enter = expandVertically() + fadeIn(),
            exit = shrinkVertically() + fadeOut(),
        ) {
            Surface(color = c.surfaceContainerLow, modifier = Modifier.fillMaxWidth()) {
                Column(
                    modifier = Modifier.fillMaxWidth().padding(horizontal = 12.dp, vertical = 8.dp),
                    verticalArrangement = Arrangement.spacedBy(6.dp),
                ) {
                    HumanCopy.quickPhrases.chunked(2).forEach { pairRow ->
                        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                            pairRow.forEach { phrase ->
                                Surface(
                                    onClick = {
                                        vm.sendMessage(phrase)
                                        showQuickKbd = false
                                    },
                                    shape = RoundedCornerShape(ExpressiveCorner.Medium),
                                    color = c.surfaceContainerHigh,
                                    contentColor = c.onSurface,
                                    modifier = Modifier.weight(1f).heightIn(min = 48.dp),
                                ) {
                                    Box(contentAlignment = Alignment.Center, modifier = Modifier.padding(horizontal = 10.dp)) {
                                        Text(phrase, style = MaterialTheme.typography.labelLarge, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Bottom Composer bar (handles navigationBars ONCE when nav bar is hidden!)
        Surface(
            color = c.surfaceContainer,
            modifier = Modifier
                .fillMaxWidth()
                .then(if (showBackButton) Modifier.navigationBarsPadding() else Modifier),
        ) {
            val hasDraft = ClRuCodec.sanitizeMessageText(draft).isNotEmpty()

            Row(
                modifier = Modifier.fillMaxWidth().padding(horizontal = 8.dp, vertical = 8.dp),
                verticalAlignment = Alignment.Bottom,
                horizontalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                IconButton(
                    onClick = { showAttachSheet = true },
                    modifier = Modifier.minimumInteractiveComponentSize().testTag("conv_attach_btn"),
                ) {
                    Icon(CyberLinkIcons.Attach, contentDescription = "Вложение", tint = c.onSurfaceVariant)
                }

                Surface(
                    shape = RoundedCornerShape(24.dp),
                    color = c.surfaceContainerHighest,
                    border = BorderStroke(1.dp, c.outlineVariant.copy(alpha = 0.25f)),
                    modifier = Modifier.weight(1f).heightIn(min = 48.dp),
                ) {
                    Row(
                        modifier = Modifier.fillMaxWidth().padding(start = 16.dp, end = 4.dp, top = 4.dp, bottom = 4.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Box(modifier = Modifier.weight(1f).padding(vertical = 8.dp)) {
                            if (draft.isEmpty()) {
                                Text("Сообщение", style = MaterialTheme.typography.bodyLarge, color = c.onSurfaceVariant)
                            }
                            BasicTextField(
                                value = draft,
                                onValueChange = { draft = it },
                                maxLines = 4,
                                textStyle = MaterialTheme.typography.bodyLarge.copy(color = c.onSurface),
                                cursorBrush = SolidColor(c.primary),
                                modifier = Modifier.fillMaxWidth().testTag("conv_message_input"),
                            )
                        }
                        IconButton(
                            onClick = { showEmojiSheet = true },
                            modifier = Modifier.size(36.dp).testTag("conv_emoji_btn"),
                        ) {
                            Icon(
                                CyberLinkIcons.Emoji,
                                contentDescription = "Эмодзи",
                                tint = c.onSurfaceVariant,
                                modifier = Modifier.size(20.dp),
                            )
                        }
                        IconButton(onClick = { showTtlDialog = true }, modifier = Modifier.size(36.dp)) {
                            Icon(
                                CyberLinkIcons.Timer,
                                contentDescription = "Исчезающее сообщение",
                                tint = if (ui.ttlSeconds > 0) c.primary else c.onSurfaceVariant,
                                modifier = Modifier.size(20.dp),
                            )
                        }
                        IconButton(onClick = { showQuickKbd = !showQuickKbd }, modifier = Modifier.size(36.dp)) {
                            Icon(
                                CyberLinkIcons.QuickGrid,
                                contentDescription = "Быстрые фразы",
                                tint = if (showQuickKbd) c.primary else c.onSurfaceVariant,
                                modifier = Modifier.size(20.dp),
                            )
                        }
                    }
                }

                ExpressiveMorphButton(
                    onClick = {
                        if (hasDraft) {
                            vm.sendMessage(draft)
                            draft = ""
                        }
                    },
                    enabled = hasDraft,
                    size = ExpressiveButtonSize.Small,
                    modifier = Modifier.width(52.dp).height(48.dp).testTag("conv_send_btn"),
                ) {
                    Icon(
                        imageVector = CyberLinkIcons.Send,
                        contentDescription = "Отправить",
                        modifier = Modifier.size(20.dp),
                    )
                }
            }
        }
    }

    // ---- Modal Sheets & Dialogs ----
    if (showEmojiSheet) {
        EmojiPickerSheet(
            recentEmojis = vm.recentEmojis(),
            onPick = { emoji ->
                draft += emoji
                vm.recordRecentEmoji(emoji)
                showEmojiSheet = false
            },
            onDismiss = { showEmojiSheet = false },
        )
    }

    if (showWallpaperSheet) {
        WallpaperStudioSheet(
            conversationKey = channelKey,
            currentSpec = activeWallpaper,
            onApply = { spec -> vm.setChannelWallpaper(channelKey, spec) },
            onReset = { vm.setChannelWallpaper(channelKey, null) },
            onDismiss = { showWallpaperSheet = false },
        )
    }

    if (showAttachSheet) {
        ModalBottomSheet(
            onDismissRequest = { showAttachSheet = false },
            containerColor = c.surfaceContainerLow,
            shape = RoundedCornerShape(topStart = ExpressiveCorner.ExtraLarge, topEnd = ExpressiveCorner.ExtraLarge),
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .verticalScroll(rememberScrollState())
                    .padding(horizontal = 16.dp, vertical = 8.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                Text("Отправить в канал", style = MaterialTheme.typography.titleLarge.emphasized(), modifier = Modifier.padding(horizontal = 8.dp))
                AttachOptionRow(CyberLinkIcons.CheckIn, "Отметка статуса", "Статус группы, количество людей и заряд") {
                    showAttachSheet = false
                    showCheckInDialog = true
                }
                AttachOptionRow(CyberLinkIcons.MedKit, "Медкарта пострадавшего", "Срочность, травма и состояние сознания", danger = true) {
                    showAttachSheet = false
                    showMedevacDialog = true
                }
                if (ui.fieldSensors.hasRealBarometer && ui.fieldSensors.pressureHpa != null) {
                    AttachOptionRow(CyberLinkIcons.Weather, "Метеосводка с датчиков", "Давление, баровысота и свет в одном пакете") {
                        showAttachSheet = false
                        vm.sendWeatherReport()
                    }
                }
                AttachOptionRow(CyberLinkIcons.Poll, "Опрос группы", "Быстрое голосование в один клик по эфиру") {
                    showAttachSheet = false
                    showPollDialog = true
                }
                AttachOptionRow(CyberLinkIcons.Pin, "Геопозиция", "Ваша точка — у собеседника появится стрелка") {
                    showAttachSheet = false
                    vm.sendMyGeo()
                }
                AttachOptionRow(CyberLinkIcons.Pen, "Рисунок или схема", "Нарисуйте пальцем с шагом назад (Undo)") {
                    showAttachSheet = false
                    showSketchDialog = true
                }
                AttachOptionRow(CyberLinkIcons.FileDoc, "Файл маршрута GPX", "Передать маршрут и метки компактным пакетом") {
                    showAttachSheet = false
                    vm.sendFilePacket("route_sirius.gpx", vm.exportGpxXml())
                }
                AttachOptionRow(
                    CyberLinkIcons.Timer,
                    "Исчезающее сообщение",
                    if (ui.ttlSeconds > 0) "Сейчас: ${HumanCopy.ttlLabel(ui.ttlSeconds)}" else "Выключено",
                ) {
                    showAttachSheet = false
                    showTtlDialog = true
                }
                AttachOptionRow(CyberLinkIcons.Sos, "Сигнал SOS", "Открытый маяк на рации каждые 30 с (SF7 и SF9)", danger = true) {
                    showAttachSheet = false
                    showSosSheet = true
                }
                Spacer(Modifier.height(16.dp))
            }
        }
    }

    if (showCheckInDialog) {
        CheckInComposerDialog(
            onDismiss = { showCheckInDialog = false },
            onSend = { statusCode, people, note ->
                vm.sendCheckIn(statusCode, people, note)
                showCheckInDialog = false
            },
        )
    }

    if (showMedevacDialog) {
        MedevacComposerDialog(
            onDismiss = { showMedevacDialog = false },
            onSend = { urgency, injury, conscious, note ->
                vm.sendMedevac(urgency, injury, conscious, note)
                showMedevacDialog = false
            },
        )
    }

    if (showPollDialog) {
        PollComposerDialog(
            onDismiss = { showPollDialog = false },
            onSend = { q, opts ->
                vm.sendPoll(q, opts)
                showPollDialog = false
            },
        )
    }

    actionMsg?.let { m ->
        ModalBottomSheet(
            onDismissRequest = { actionMsg = null },
            containerColor = c.surfaceContainerLow,
            shape = RoundedCornerShape(topStart = ExpressiveCorner.ExtraLarge, topEnd = ExpressiveCorner.ExtraLarge),
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .verticalScroll(rememberScrollState())
                    .padding(horizontal = 16.dp, vertical = 8.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceEvenly) {
                    listOf("👍", "👀", "📍", "🆘").forEach { emoji ->
                        Surface(
                            onClick = {
                                vm.toggleReaction(m.id, emoji)
                                actionMsg = null
                            },
                            shape = CircleShape,
                            color = c.surfaceContainerHigh,
                            modifier = Modifier.size(52.dp),
                        ) {
                            Box(contentAlignment = Alignment.Center) {
                                Text(emoji, style = MaterialTheme.typography.titleLarge)
                            }
                        }
                    }
                }
                AttachOptionRow(CyberLinkIcons.Reply, "Ответить", "Прикрепить цитату к новому сообщению") {
                    vm.setReplyTarget(m)
                    actionMsg = null
                }
                AttachOptionRow(CyberLinkIcons.VolumeUp, "Озвучить вслух", "Прочитать сообщение голосом (без рук)") {
                    vm.speakText(ClRuCodec.previewText(m.text))
                    actionMsg = null
                }
                AttachOptionRow(CyberLinkIcons.Copy, "Копировать текст", "Скопировать содержимое в буфер обмена") {
                    clipboard.setText(AnnotatedString(ClRuCodec.previewText(m.text)))
                    vm.emitSnack("Текст скопирован")
                    actionMsg = null
                }
                if (isSim) {
                    AttachOptionRow(CyberLinkIcons.Forward, "Переслать в «Отряд»", "Отправить копию в канал стенда") {
                        vm.forwardMessage(m, ChatChannel.Squad)
                        actionMsg = null
                    }
                }
                AttachOptionRow(CyberLinkIcons.Share, "Экспорт переписки", "Поделиться текстовой историей этого канала") {
                    val share = Intent(Intent.ACTION_SEND).apply {
                        type = "text/plain"
                        putExtra(Intent.EXTRA_SUBJECT, "CyberLink 433 — $channelTitle")
                        putExtra(Intent.EXTRA_TEXT, vm.exportChannelTranscript())
                    }
                    runCatching { ctx.startActivity(Intent.createChooser(share, "Экспорт переписки")) }
                    actionMsg = null
                }
                AttachOptionRow(CyberLinkIcons.Bookmark, if (ui.pinnedMsgId == m.id) "Открепить" else "Закрепить вверху", "Быстрый доступ в шапке чата") {
                    vm.pinMessage(m.id)
                    actionMsg = null
                }
                if (ui.prefs.isProMode) {
                    AttachOptionRow(CyberLinkIcons.Info, "Паспорт радиопакета", "Статус, размер UTF-8 и телеметрия рации") {
                        inspectMsg = m
                        actionMsg = null
                    }
                }
                AttachOptionRow(CyberLinkIcons.Trash, "Удалить сообщение", "Убрать из истории на этом устройстве", danger = true) {
                    vm.deleteMessage(m.id)
                    actionMsg = null
                }
                Spacer(Modifier.height(14.dp))
            }
        }
    }

    if (showTtlDialog) {
        AlertDialog(
            onDismissRequest = { showTtlDialog = false },
            containerColor = c.surfaceContainerHigh,
            shape = RoundedCornerShape(ExpressiveCorner.ExtraLarge),
            icon = { Icon(CyberLinkIcons.Timer, contentDescription = null, tint = c.secondary) },
            title = { Text("Исчезающее сообщение", style = MaterialTheme.typography.headlineSmall) },
            text = {
                Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    Text(
                        "Новые сообщения исчезнут у вас и у собеседника через выбранное время.",
                        style = MaterialTheme.typography.bodyMedium,
                        color = c.onSurfaceVariant,
                    )
                    ExpressiveConnectedGroup(
                        options = HumanCopy.ttlOptions,
                        selected = HumanCopy.ttlOptions.firstOrNull { it.first == ui.ttlSeconds } ?: HumanCopy.ttlOptions.first(),
                        labelOf = { it.second },
                        onSelect = {
                            vm.setTtl(it.first)
                            showTtlDialog = false
                        },
                    )
                }
            },
            confirmButton = { TextButton(onClick = { showTtlDialog = false }) { Text("Закрыть") } },
        )
    }

    if (showSketchDialog) {
        SketchComposerDialog(
            onDismiss = { showSketchDialog = false },
            onSend = { encoded ->
                vm.sendMessage(encoded, bypassTtl = true)
                showSketchDialog = false
            },
        )
    }

    if (showSosSheet) {
        HeroExpressiveScope {
            ModalBottomSheet(
                onDismissRequest = { showSosSheet = false },
                containerColor = c.surfaceContainerLow,
                shape = RoundedCornerShape(topStart = ExpressiveCorner.ExtraLarge, topEnd = ExpressiveCorner.ExtraLarge),
            ) {
                SosSlideSheetContent(
                    onTrigger = {
                        showSosSheet = false
                        vm.startSos()
                    },
                    onCancel = { showSosSheet = false },
                )
            }
        }
    }

    if (showKeyDialog) {
        HeroExpressiveScope {
            AlertDialog(
                onDismissRequest = { showKeyDialog = false },
                containerColor = c.surfaceContainerHigh,
                shape = RoundedCornerShape(ExpressiveCorner.ExtraLarge),
                icon = { Icon(CyberLinkIcons.Lock, contentDescription = null, tint = c.secondary) },
                title = { Text("Ключ шифрования", style = MaterialTheme.typography.headlineSmall) },
                text = {
                    Column(
                        horizontalAlignment = Alignment.CenterHorizontally,
                        verticalArrangement = Arrangement.spacedBy(12.dp),
                        modifier = Modifier.fillMaxWidth(),
                    ) {
                        when {
                            state.waitingSas && state.sas.isNotEmpty() -> {
                                SasIdenticonView(sasCode = state.sas)
                                Text(RfLabMath.sasPairs(state.sas), style = MaterialTheme.typography.titleLarge.emphasized().tabular())
                                Text(
                                    text = "Сравните узор и цифры с экраном второй рации.",
                                    style = MaterialTheme.typography.bodyMedium,
                                    color = c.onSurfaceVariant,
                                    textAlign = TextAlign.Center,
                                )
                            }
                            !state.peerFp.isNullOrBlank() -> {
                                Text("Отпечаток ключа собеседника", style = MaterialTheme.typography.labelLarge, color = c.onSurfaceVariant)
                                Text(
                                    text = state.peerFp,
                                    style = MaterialTheme.typography.titleMedium.copy(fontFamily = FontFamily.Monospace).emphasized().tabular(),
                                    textAlign = TextAlign.Center,
                                )
                                Text(
                                    text = "Канал защищён на рации. Код сверки (SAS) показывается только во время спаривания.",
                                    style = MaterialTheme.typography.bodySmall,
                                    color = c.onSurfaceVariant,
                                    textAlign = TextAlign.Center,
                                )
                            }
                            else -> {
                                Text(
                                    text = "Отпечаток ключа: ${HumanCopy.NO_DATA}",
                                    style = MaterialTheme.typography.titleMedium.emphasized(),
                                    color = c.onSurfaceVariant,
                                    textAlign = TextAlign.Center,
                                )
                                Text(
                                    text = "Код сверки (SAS) показывается только при активном спаривании.",
                                    style = MaterialTheme.typography.bodySmall,
                                    color = c.onSurfaceVariant,
                                    textAlign = TextAlign.Center,
                                )
                            }
                        }
                    }
                },
                confirmButton = { TextButton(onClick = { showKeyDialog = false }) { Text("Закрыть") } },
            )
        }
    }

    hardwareHintLever?.let { isLever ->
        AlertDialog(
            onDismissRequest = { hardwareHintLever = null },
            containerColor = c.surfaceContainerHigh,
            shape = RoundedCornerShape(ExpressiveCorner.ExtraLarge),
            title = { Text(if (isLever) "Где рычажок антенны" else "Где отсек радиоблока", style = MaterialTheme.typography.headlineSmall) },
            text = {
                Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(12.dp), modifier = Modifier.fillMaxWidth()) {
                    RadioNodeHintDiagram(highlightLever = isLever)
                    Text(
                        text = if (isLever) "Щёлкните рычажок антенны сверху рации. Сообщения уже ждут в очереди и улетят сами."
                        else "Вставьте радиоблок в отсек снизу рации до щелчка. Сообщения подождут.",
                        style = MaterialTheme.typography.bodyMedium,
                        color = c.onSurfaceVariant,
                        textAlign = TextAlign.Center,
                    )
                }
            },
            confirmButton = { TextButton(onClick = { hardwareHintLever = null }) { Text("Понятно") } },
        )
    }

    inspectMsg?.let { m ->
        ModalBottomSheet(
            onDismissRequest = { inspectMsg = null },
            containerColor = c.surfaceContainerLow,
            shape = RoundedCornerShape(topStart = ExpressiveCorner.ExtraLarge, topEnd = ExpressiveCorner.ExtraLarge),
        ) {
            PacketPassportContent(msg = m, state = state)
        }
    }
}

@Composable
private fun CheckInComposerDialog(
    onDismiss: () -> Unit,
    onSend: (String, Int, String) -> Unit,
) {
    val c = MaterialTheme.colorScheme
    var status by remember { mutableStateOf("ok") }
    var people by remember { mutableIntStateOf(2) }
    var note by remember { mutableStateOf("") }

    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = c.surfaceContainerHigh,
        shape = RoundedCornerShape(ExpressiveCorner.ExtraLarge),
        icon = { Icon(CyberLinkIcons.CheckIn, contentDescription = null, tint = c.primary) },
        title = { Text("Отметка статуса", style = MaterialTheme.typography.headlineSmall) },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                HumanCopy.checkInStatusLabels.entries.chunked(2).forEach { pair ->
                    Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        pair.forEach { (code, label) ->
                            FilterChip(
                                selected = status == code,
                                onClick = { status = code },
                                label = { Text(label, maxLines = 1) },
                                modifier = Modifier.weight(1f),
                            )
                        }
                    }
                }
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text("Человек в группе:", style = MaterialTheme.typography.bodyMedium, modifier = Modifier.weight(1f))
                    TextButton(onClick = { people = maxOf(1, people - 1) }) { Text("−") }
                    Text(people.toString(), style = MaterialTheme.typography.titleMedium.emphasized().tabular())
                    TextButton(onClick = { people = minOf(12, people + 1) }) { Text("+") }
                }
                OutlinedTextField(
                    value = note,
                    onValueChange = { note = it.take(44) },
                    singleLine = true,
                    label = { Text("Короткая заметка (необязательно)") },
                    modifier = Modifier.fillMaxWidth(),
                )
            }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Отмена") } },
        confirmButton = {
            ExpressiveMorphButton(onClick = { onSend(status, people, note) }) { Text("Отправить") }
        },
    )
}

@Composable
private fun MedevacComposerDialog(
    onDismiss: () -> Unit,
    onSend: (String, String, Boolean, String) -> Unit,
) {
    val c = MaterialTheme.colorScheme
    var urgency by remember { mutableStateOf("red") }
    var injury by remember { mutableStateOf(HumanCopy.medInjuryPresets.first()) }
    var conscious by remember { mutableStateOf(true) }
    var note by remember { mutableStateOf("") }

    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = c.surfaceContainerHigh,
        shape = RoundedCornerShape(ExpressiveCorner.ExtraLarge),
        icon = { Icon(CyberLinkIcons.MedKit, contentDescription = null, tint = c.error) },
        title = { Text("Медкарта пострадавшего", style = MaterialTheme.typography.headlineSmall) },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                ExpressiveConnectedGroup(
                    options = listOf("red", "yellow", "green"),
                    selected = urgency,
                    labelOf = { HumanCopy.medUrgencyLabels[it] ?: it },
                    onSelect = { urgency = it },
                )
                HumanCopy.medInjuryPresets.chunked(2).forEach { pair ->
                    Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                        pair.forEach { preset ->
                            FilterChip(
                                selected = injury == preset,
                                onClick = { injury = preset },
                                label = { Text(preset, maxLines = 1) },
                                modifier = Modifier.weight(1f),
                            )
                        }
                    }
                }
                Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                    Text("В сознании", style = MaterialTheme.typography.bodyMedium, modifier = Modifier.weight(1f))
                    Switch(checked = conscious, onCheckedChange = { conscious = it })
                }
                OutlinedTextField(
                    value = note,
                    onValueChange = { note = it.take(44) },
                    singleLine = true,
                    label = { Text("Детали / ориентир") },
                    modifier = Modifier.fillMaxWidth(),
                )
            }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Отмена") } },
        confirmButton = {
            ExpressiveMorphButton(
                onClick = { onSend(urgency, injury, conscious, note) },
                danger = urgency == "red",
                modifier = Modifier.testTag("medevac_send_btn"),
            ) { Text("Отправить") }
        },
    )
}

@Composable
private fun PollComposerDialog(
    onDismiss: () -> Unit,
    onSend: (String, List<String>) -> Unit,
) {
    val c = MaterialTheme.colorScheme
    var question by remember { mutableStateOf("Идём дальше к привалу?") }
    var opt1 by remember { mutableStateOf("Да, выходим") }
    var opt2 by remember { mutableStateOf("Ждём 15 минут") }
    var opt3 by remember { mutableStateOf("Нужен привал") }

    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = c.surfaceContainerHigh,
        shape = RoundedCornerShape(ExpressiveCorner.ExtraLarge),
        icon = { Icon(CyberLinkIcons.Poll, contentDescription = null, tint = c.primary) },
        title = { Text("Опрос группы", style = MaterialTheme.typography.headlineSmall) },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedTextField(
                    value = question,
                    onValueChange = { question = it.take(48) },
                    singleLine = true,
                    label = { Text("Вопрос") },
                    modifier = Modifier.fillMaxWidth(),
                )
                OutlinedTextField(value = opt1, onValueChange = { opt1 = it.take(22) }, singleLine = true, label = { Text("Вариант 1") }, modifier = Modifier.fillMaxWidth())
                OutlinedTextField(value = opt2, onValueChange = { opt2 = it.take(22) }, singleLine = true, label = { Text("Вариант 2") }, modifier = Modifier.fillMaxWidth())
                OutlinedTextField(value = opt3, onValueChange = { opt3 = it.take(22) }, singleLine = true, label = { Text("Вариант 3 (необязательно)") }, modifier = Modifier.fillMaxWidth())
            }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Отмена") } },
        confirmButton = {
            ExpressiveMorphButton(
                onClick = { onSend(question, listOf(opt1, opt2, opt3).filter { it.isNotBlank() }) },
                enabled = question.isNotBlank() && opt1.isNotBlank() && opt2.isNotBlank(),
                modifier = Modifier.testTag("poll_send_btn"),
            ) { Text("Создать опрос") }
        },
    )
}

@Composable
private fun PinnedActionBar(
    ui: RadioUiState,
    state: NodeState,
    nowMs: Long,
    onStopSos: () -> Unit,
    onDismissSosError: () -> Unit,
    onStopSwap: () -> Unit,
    onShowLeverHint: () -> Unit,
    onShowPodHint: () -> Unit,
) {
    val c = MaterialTheme.colorScheme
    data class BarSpec(
        val bg: Color,
        val fg: Color,
        val text: String,
        val actionLabel: String,
        val a11yDescription: String,
        val onClick: () -> Unit,
    )
    val bar: BarSpec? = when {
        ui.sosError != null -> BarSpec(
            bg = c.error,
            fg = c.onError,
            text = ui.sosError,
            actionLabel = "Закрыть",
            a11yDescription = "${ui.sosError}. Нажмите, чтобы закрыть",
            onClick = onDismissSosError,
        )
        state.sos -> BarSpec(
            bg = c.error,
            fg = c.onError,
            text = "Маяк SOS активен · отправлено: ${state.sosSent}",
            actionLabel = "Остановить",
            a11yDescription = "Сигнал SOS активен, отправлено ${state.sosSent}. Нажмите, чтобы остановить маяк SOS",
            onClick = onStopSos,
        )
        ui.batterySwapStartedAtMs > 0L -> {
            val left = 20 - ((nowMs - ui.batterySwapStartedAtMs) / 1000L).toInt()
            val msg = if (left > 0) "Замена батареи: память держится ещё $left сек" else "Замена завершена — проверьте питание"
            BarSpec(c.tertiaryContainer, c.onTertiaryContainer, msg, "Готово", msg, onStopSwap)
        }
        state.antennaOn == false -> BarSpec(
            c.tertiaryContainer,
            c.onTertiaryContainer,
            "Антенна выключена рычажком сверху рации",
            "Подсказка",
            "Антенна выключена рычажком сверху рации",
            onShowLeverHint,
        )
        state.podOk == false || state.mtu == 0 -> BarSpec(
            c.errorContainer,
            c.onErrorContainer,
            "Радиоблок не вставлен в отсек снизу",
            "Подсказка",
            "Радиоблок не вставлен в отсек снизу",
            onShowPodHint,
        )
        else -> null
    }
    AnimatedVisibility(visible = bar != null) {
        if (bar != null) {
            Surface(
                onClick = bar.onClick,
                color = bar.bg,
                contentColor = bar.fg,
                modifier = Modifier
                    .fillMaxWidth()
                    .heightIn(min = 42.dp)
                    .semantics { contentDescription = bar.a11yDescription },
            ) {
                Row(
                    modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(10.dp),
                ) {
                    Icon(CyberLinkIcons.Alert, contentDescription = null, modifier = Modifier.size(18.dp))
                    Text(
                        text = bar.text,
                        style = MaterialTheme.typography.labelLarge.tabular(),
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.weight(1f),
                    )
                    Text(bar.actionLabel, style = MaterialTheme.typography.labelLarge.emphasized())
                }
            }
        }
    }
}

@OptIn(ExperimentalFoundationApi::class, ExperimentalMaterial3ExpressiveApi::class)
@Composable
private fun MessageBubbleRow(
    msg: RadioMessage,
    isPro: Boolean,
    sf: Int?,
    myGps: GpsPoint?,
    nowMs: Long,
    reactions: List<String>,
    pollVotes: Map<Int, Int>,
    myPollChoice: Int?,
    onOpenFind: () -> Unit,
    onSwipeReply: () -> Unit,
    onLongPress: () -> Unit,
    onVotePoll: (Int) -> Unit,
    onShareFile: (ClRuCodec.FilePacketPayload) -> Unit,
    onInspect: () -> Unit,
) {
    val c = MaterialTheme.colorScheme
    val haptic = LocalHapticFeedback.current
    val reduced = LocalReducedMotion.current
    val scope = rememberCoroutineScope()
    val isOut = msg.status.isOutgoing
    val isSos = msg.status == MsgStatus.SosRx || msg.status == MsgStatus.SosTx
    val env = remember(msg.text) { ClRuCodec.parseEnvelope(msg.text) }
    val shape = if (isOut) {
        RoundedCornerShape(topStart = 20.dp, topEnd = 20.dp, bottomStart = 20.dp, bottomEnd = 4.dp)
    } else {
        RoundedCornerShape(topStart = 20.dp, topEnd = 20.dp, bottomStart = 4.dp, bottomEnd = 20.dp)
    }
    val bubbleBg = when {
        isSos -> c.errorContainer
        isOut -> c.primaryContainer
        else -> c.surfaceContainerHigh
    }
    val bubbleFg = when {
        isSos -> c.onErrorContainer
        isOut -> c.onPrimaryContainer
        else -> c.onSurface
    }

    // 120 Hz zero-lag Swipe-to-Reply: 1:1 snapTo() during drag, critically damped spring on release, GPU translationX
    val dragAnim = remember(msg.id) { Animatable(0f) }
    var triggeredHaptic by remember(msg.id) { mutableStateOf(false) }

    Box(
        modifier = Modifier
            .fillMaxWidth()
            .pointerInput(msg.id) {
                detectHorizontalDragGestures(
                    onHorizontalDrag = { _, delta ->
                        val next = (dragAnim.value + delta * 0.62f).coerceIn(0f, 108f)
                        if (next >= 72f && !triggeredHaptic) {
                            haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                            triggeredHaptic = true
                        }
                        scope.launch { dragAnim.snapTo(next) }
                    },
                    onDragEnd = {
                        if (dragAnim.value >= 68f) onSwipeReply()
                        triggeredHaptic = false
                        scope.launch { dragAnim.animateTo(0f, spring(dampingRatio = 0.76f, stiffness = 600f)) }
                    },
                    onDragCancel = {
                        triggeredHaptic = false
                        scope.launch { dragAnim.animateTo(0f, spring(dampingRatio = 0.76f, stiffness = 600f)) }
                    },
                )
            },
    ) {
        val currentDrag = dragAnim.value
        if (currentDrag > 6f) {
            val scale = (currentDrag / 72f).coerceIn(0.45f, 1.12f)
            Surface(
                shape = CircleShape,
                color = c.secondaryContainer,
                contentColor = c.onSecondaryContainer,
                modifier = Modifier
                    .align(Alignment.CenterStart)
                    .padding(start = 6.dp)
                    .size(34.dp)
                    .graphicsLayer {
                        scaleX = if (reduced) 1f else scale
                        scaleY = if (reduced) 1f else scale
                        alpha = (currentDrag / 54f).coerceIn(0f, 1f)
                    },
            ) {
                Box(contentAlignment = Alignment.Center) {
                    Icon(CyberLinkIcons.Reply, contentDescription = null, modifier = Modifier.size(18.dp))
                }
            }
        }

        Column(
            modifier = Modifier
                .fillMaxWidth()
                .graphicsLayer {
                    translationX = if (reduced) 0f else dragAnim.value
                },
            horizontalAlignment = if (isOut) Alignment.End else Alignment.Start,
        ) {
            Surface(
                shape = shape,
                color = bubbleBg,
                contentColor = bubbleFg,
                border = BorderStroke(1.dp, c.outlineVariant.copy(alpha = 0.2f)),
                modifier = Modifier
                    .widthIn(min = 78.dp, max = 304.dp)
                    .clip(shape)
                    .combinedClickable(onClick = onInspect, onLongClick = onLongPress),
            ) {
                Column(modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp)) {
                    // Quoted reply header
                    env.reply?.let { rep ->
                        Surface(
                            shape = RoundedCornerShape(10.dp),
                            color = bubbleFg.copy(alpha = 0.1f),
                            modifier = Modifier.fillMaxWidth().padding(bottom = 6.dp),
                        ) {
                            Row(
                                modifier = Modifier.padding(horizontal = 8.dp, vertical = 5.dp),
                                verticalAlignment = Alignment.CenterVertically,
                                horizontalArrangement = Arrangement.spacedBy(6.dp),
                            ) {
                                Box(modifier = Modifier.width(3.dp).height(18.dp).clip(CircleShape).background(c.primary))
                                Text(
                                    text = rep.quote.ifEmpty { "Ответ на #${rep.msgId}" },
                                    style = MaterialTheme.typography.labelSmall,
                                    color = bubbleFg.copy(alpha = 0.85f),
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                )
                            }
                        }
                    }

                    // Open SOS beacon authenticity notice (never authenticated / never delivered)
                    if (msg.status == MsgStatus.SosRx) {
                        Text(
                            text = "Открытый маяк SOS · без проверки подлинности",
                            style = MaterialTheme.typography.labelSmall.emphasized(),
                            color = c.error,
                            modifier = Modifier.padding(bottom = 4.dp),
                        )
                    } else if (msg.status == MsgStatus.SosTx) {
                        Text(
                            text = "Маяк SOS в эфире · без подтверждения",
                            style = MaterialTheme.typography.labelSmall.emphasized(),
                            color = c.error,
                            modifier = Modifier.padding(bottom = 4.dp),
                        )
                    }

                    // Dead-drop slot header
                    env.deadDrop?.let { drop ->
                        Text(
                            text = "Тайник #${drop.slot}",
                            style = MaterialTheme.typography.labelSmall.emphasized(),
                            color = c.tertiary,
                            modifier = Modifier.padding(bottom = 3.dp),
                        )
                    }

                    when {
                        env.medevac != null -> {
                            val med = env.medevac
                            val (uBg, uFg) = when (med.urgency) {
                                "red" -> c.error to c.onError
                                "yellow" -> c.tertiary to c.onTertiary
                                else -> c.primary to c.onPrimary
                            }
                            Column(verticalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.widthIn(min = 210.dp)) {
                                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                    Surface(shape = CircleShape, color = uBg, contentColor = uFg) {
                                        Row(
                                            modifier = Modifier.padding(horizontal = 10.dp, vertical = 3.dp),
                                            verticalAlignment = Alignment.CenterVertically,
                                            horizontalArrangement = Arrangement.spacedBy(4.dp),
                                        ) {
                                            Icon(CyberLinkIcons.MedKit, contentDescription = null, modifier = Modifier.size(14.dp))
                                            Text(med.urgencyLabel, style = MaterialTheme.typography.labelMedium.emphasized())
                                        }
                                    }
                                    Text(
                                        text = if (med.conscious) "В сознании" else "Без сознания",
                                        style = MaterialTheme.typography.labelSmall.emphasized(),
                                        color = if (med.conscious) bubbleFg else c.error,
                                    )
                                }
                                Text(med.injury, style = MaterialTheme.typography.titleSmall.emphasized())
                                if (med.note.isNotEmpty()) {
                                    Text(med.note, style = MaterialTheme.typography.bodyMedium)
                                }
                            }
                        }
                        env.weather != null -> {
                            val wx = env.weather
                            Column(verticalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.widthIn(min = 210.dp)) {
                                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                    Icon(CyberLinkIcons.Weather, contentDescription = null, tint = c.primary, modifier = Modifier.size(18.dp))
                                    Text("Метеосводка с датчиков", style = MaterialTheme.typography.titleSmall.emphasized())
                                }
                                Text(
                                    text = "${wx.pressureHpa} гПа · высота ~${wx.altitudeM} м · ${wx.lux} лк · ${wx.magUt} мкТл",
                                    style = MaterialTheme.typography.labelMedium.tabular(),
                                    color = bubbleFg.copy(alpha = 0.88f),
                                )
                                if (wx.note.isNotEmpty()) {
                                    Text(wx.note, style = MaterialTheme.typography.bodySmall, color = bubbleFg.copy(alpha = 0.8f))
                                }
                            }
                        }
                        env.poll != null -> {
                            val poll = env.poll
                            val totalVotes = pollVotes.values.sum().coerceAtLeast(1)
                            Column(verticalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.widthIn(min = 228.dp)) {
                                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                    Icon(CyberLinkIcons.Poll, contentDescription = null, tint = c.primary, modifier = Modifier.size(18.dp))
                                    Text(poll.question, style = MaterialTheme.typography.titleSmall.emphasized())
                                }
                                poll.options.forEachIndexed { idx, optLabel ->
                                    val cnt = pollVotes[idx] ?: 0
                                    val frac = if (pollVotes.values.sum() == 0) 0f else cnt.toFloat() / totalVotes
                                    val chosen = myPollChoice == idx
                                    val barFill by animateFloatAsState(
                                        targetValue = frac,
                                        animationSpec = MaterialTheme.motionScheme.defaultEffectsSpec(),
                                        label = "pollBar",
                                    )
                                    Surface(
                                        onClick = { onVotePoll(idx) },
                                        shape = RoundedCornerShape(12.dp),
                                        color = if (chosen) c.primary.copy(alpha = 0.18f) else bubbleFg.copy(alpha = 0.08f),
                                        border = BorderStroke(if (chosen) 1.5.dp else 1.dp, if (chosen) c.primary else bubbleFg.copy(alpha = 0.18f)),
                                        modifier = Modifier.fillMaxWidth().testTag("poll_opt_${msg.id}_$idx"),
                                    ) {
                                        Box(modifier = Modifier.fillMaxWidth()) {
                                            Box(
                                                modifier = Modifier
                                                    .matchParentSize()
                                                    .graphicsLayer {
                                                        scaleX = barFill
                                                        transformOrigin = androidx.compose.ui.graphics.TransformOrigin(0f, 0.5f)
                                                    }
                                                    .background(c.primary.copy(alpha = 0.22f)),
                                            )
                                            Row(
                                                modifier = Modifier.fillMaxWidth().padding(horizontal = 10.dp, vertical = 8.dp),
                                                verticalAlignment = Alignment.CenterVertically,
                                            ) {
                                                Text(optLabel, style = MaterialTheme.typography.bodyMedium, modifier = Modifier.weight(1f))
                                                Text(
                                                    text = if (cnt > 0) "$cnt" else "0",
                                                    style = MaterialTheme.typography.labelMedium.emphasized().tabular(),
                                                    color = if (chosen) c.primary else bubbleFg.copy(alpha = 0.78f),
                                                )
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        env.filePacket != null -> {
                            val fp = env.filePacket
                            Column(verticalArrangement = Arrangement.spacedBy(6.dp), modifier = Modifier.widthIn(min = 210.dp)) {
                                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                    Icon(CyberLinkIcons.FileDoc, contentDescription = null, tint = c.primary, modifier = Modifier.size(20.dp))
                                    Column(modifier = Modifier.weight(1f)) {
                                        Text(fp.fileName, style = MaterialTheme.typography.titleSmall.emphasized(), maxLines = 1, overflow = TextOverflow.Ellipsis)
                                        Text("Пакет · ${fp.totalChunks} ч.", style = MaterialTheme.typography.labelSmall.tabular(), color = bubbleFg.copy(alpha = 0.78f))
                                    }
                                }
                                if (fp.preview.isNotEmpty()) {
                                    Text(fp.preview, style = MaterialTheme.typography.bodySmall, maxLines = 2, overflow = TextOverflow.Ellipsis, color = bubbleFg.copy(alpha = 0.85f))
                                }
                                ExpressiveMorphButton(onClick = { onShareFile(fp) }, tonal = true, modifier = Modifier.fillMaxWidth()) {
                                    Icon(CyberLinkIcons.Share, contentDescription = null, modifier = Modifier.size(16.dp))
                                    Spacer(Modifier.width(6.dp))
                                    Text("Поделиться файлом")
                                }
                            }
                        }
                        env.checkIn != null -> {
                            val chk = env.checkIn
                            val badgeColor = if (chk.statusCode == "help") c.error else c.primary
                            val badgeFg = if (chk.statusCode == "help") c.onError else c.onPrimary
                            Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                    Surface(shape = CircleShape, color = badgeColor, contentColor = badgeFg) {
                                        Text(
                                            text = chk.statusLabel,
                                            style = MaterialTheme.typography.labelMedium.emphasized(),
                                            modifier = Modifier.padding(horizontal = 10.dp, vertical = 3.dp),
                                        )
                                    }
                                    Text(
                                        text = "Людей: ${chk.peopleCount} · АКБ ${chk.batteryPct}%",
                                        style = MaterialTheme.typography.labelSmall.tabular(),
                                        color = bubbleFg.copy(alpha = 0.8f),
                                    )
                                }
                                if (chk.note.isNotEmpty()) {
                                    Text(text = chk.note, style = MaterialTheme.typography.bodyMedium)
                                }
                            }
                        }
                        env.sketch != null -> {
                            Canvas(
                                modifier = Modifier
                                    .size(180.dp)
                                    .clip(RoundedCornerShape(ExpressiveCorner.Medium))
                                    .background(c.surfaceContainerLowest),
                            ) {
                                val sx = size.width / 256f
                                val sy = size.height / 256f
                                for (stroke in env.sketch) {
                                    if (stroke.size < 2) continue
                                    val path = Path()
                                    stroke.forEachIndexed { idx, (x, y) ->
                                        if (idx == 0) path.moveTo(x * sx, y * sy) else path.lineTo(x * sx, y * sy)
                                    }
                                    drawPath(path, color = c.primary, style = Stroke(width = 4.5f, cap = StrokeCap.Round, join = StrokeJoin.Round))
                                }
                            }
                        }
                        env.geo != null -> {
                            val g = env.geo
                            Canvas(
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .height(104.dp)
                                    .clip(RoundedCornerShape(ExpressiveCorner.Medium))
                                    .background(c.surfaceContainerLow),
                            ) {
                                val gridCol = c.outlineVariant.copy(alpha = 0.5f)
                                for (i in 1..3) {
                                    drawLine(gridCol, Offset(0f, size.height * i / 4f), Offset(size.width, size.height * i / 4f), 1f)
                                    drawLine(gridCol, Offset(size.width * i / 4f, 0f), Offset(size.width * i / 4f, size.height), 1f)
                                }
                                drawCircle(c.primary.copy(alpha = 0.22f), radius = 28f, center = Offset(size.width / 2f, size.height / 2f))
                                drawCircle(c.error, radius = 9f, center = Offset(size.width / 2f, size.height / 2f))
                            }
                            Spacer(Modifier.height(6.dp))
                            Text(if (isOut) "Моя геопозиция" else "Геопозиция", style = MaterialTheme.typography.titleSmall.emphasized())
                            val distLabel = if (!isOut && myGps != null) {
                                "${HumanCopy.distanceText(RfLabMath.distanceMeters(myGps, GpsPoint(g.lat, g.lon)))} от вас · "
                            } else ""
                            Text(
                                text = "$distLabel${String.format(Locale.US, "%.5f, %.5f", g.lat, g.lon)}",
                                style = MaterialTheme.typography.bodySmall.tabular(),
                                color = bubbleFg.copy(alpha = 0.8f),
                            )
                            if (env.label.isNotEmpty()) {
                                Spacer(Modifier.height(2.dp))
                                Text(text = env.label, style = MaterialTheme.typography.bodyMedium)
                            }
                            if (!isOut) {
                                Spacer(Modifier.height(6.dp))
                                ExpressiveMorphButton(onClick = onOpenFind, tonal = true, modifier = Modifier.fillMaxWidth()) {
                                    Icon(CyberLinkIcons.CompassOutlined, contentDescription = null, modifier = Modifier.size(18.dp))
                                    Spacer(Modifier.width(6.dp))
                                    Text("Вести по стрелке")
                                }
                            }
                        }
                        else -> {
                            Text(text = env.text, style = MaterialTheme.typography.bodyLarge)
                        }
                    }

                    Spacer(Modifier.height(4.dp))
                    Row(
                        modifier = Modifier.align(Alignment.End),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(4.dp),
                    ) {
                        if (isPro) {
                            val ms = msg.rttMs?.takeIf { it > 0 } ?: msg.toaMs?.takeIf { it > 0 }
                            val utf8Bytes = ClRuCodec.utf8Len(msg.text)
                            val sfPart = sf?.let { "SF$it · " }.orEmpty()
                            val msPart = ms?.let { "${it}ms · " }.orEmpty()
                            Text(
                                text = "$sfPart$msPart${utf8Bytes}B",
                                style = MaterialTheme.typography.labelSmall.copy(fontFamily = FontFamily.Monospace).tabular(),
                                color = bubbleFg.copy(alpha = 0.72f),
                            )
                        }
                        if (env.ttlSeconds > 0) {
                            val left = maxOf(0L, env.ttlSeconds - (nowMs - msg.seenAtMs) / 1000L)
                            Icon(CyberLinkIcons.Timer, contentDescription = null, modifier = Modifier.size(12.dp), tint = bubbleFg.copy(alpha = 0.75f))
                            Text(
                                text = "${left / 60}:${(left % 60).toString().padStart(2, '0')}",
                                style = MaterialTheme.typography.labelSmall.tabular(),
                                color = bubbleFg.copy(alpha = 0.75f),
                            )
                        }
                        Text(
                            text = formatHhMm(msg.seenAtMs),
                            style = MaterialTheme.typography.labelSmall.tabular(),
                            color = bubbleFg.copy(alpha = 0.75f),
                        )
                        if (isOut) {
                            AnimatedDeliveryTick(outbox = false, msg = msg, tint = if (msg.status == MsgStatus.TxFail) c.error else bubbleFg)
                        }
                    }
                }
            }

            if (reactions.isNotEmpty()) {
                Row(
                    modifier = Modifier.padding(top = 3.dp, start = 4.dp, end = 4.dp),
                    horizontalArrangement = Arrangement.spacedBy(4.dp),
                ) {
                    reactions.forEach { emoji ->
                        Surface(
                            shape = CircleShape,
                            color = c.surfaceContainerHighest,
                            border = BorderStroke(1.dp, c.outlineVariant.copy(alpha = 0.35f)),
                        ) {
                            Text(emoji, style = MaterialTheme.typography.labelMedium, modifier = Modifier.padding(horizontal = 7.dp, vertical = 2.dp))
                        }
                    }
                }
            }

            if (msg.status == MsgStatus.TxFail) {
                Spacer(Modifier.height(4.dp))
                Text(
                    text = "Не доставлено",
                    style = MaterialTheme.typography.labelSmall,
                    color = c.error,
                    modifier = Modifier.padding(end = 6.dp),
                )
            }
        }
    }
}

@Composable
private fun OutboxBubbleRow(
    item: OutboxItem,
    onRetry: () -> Unit,
) {
    val c = MaterialTheme.colorScheme
    Column(modifier = Modifier.fillMaxWidth(), horizontalAlignment = Alignment.End) {
        Surface(
            shape = RoundedCornerShape(20.dp, 20.dp, 4.dp, 20.dp),
            color = c.secondaryContainer,
            contentColor = c.onSecondaryContainer,
            modifier = Modifier.widthIn(min = 72.dp, max = 300.dp),
        ) {
            Column(modifier = Modifier.padding(horizontal = 12.dp, vertical = 8.dp)) {
                Text(text = ClRuCodec.previewText(item.text), style = MaterialTheme.typography.bodyLarge)
                Spacer(Modifier.height(3.dp))
                Row(
                    modifier = Modifier.align(Alignment.End),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(4.dp),
                ) {
                    Text(
                        text = if (item.hold) "В пачке" else "В очереди",
                        style = MaterialTheme.typography.labelSmall,
                        color = c.onSecondaryContainer.copy(alpha = 0.75f),
                    )
                    Icon(CyberLinkIcons.Clock, contentDescription = "В очереди", modifier = Modifier.size(14.dp))
                }
            }
        }
        if (item.error != null) {
            Spacer(Modifier.height(4.dp))
            ExpressiveMorphButton(onClick = onRetry, danger = true, size = ExpressiveButtonSize.Small) {
                Icon(CyberLinkIcons.Retry, contentDescription = null, modifier = Modifier.size(16.dp))
                Spacer(Modifier.width(6.dp))
                Text("Повторить")
            }
        }
    }
}

@Composable
private fun AttachOptionRow(
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    title: String,
    subtitle: String,
    danger: Boolean = false,
    onClick: () -> Unit,
) {
    val c = MaterialTheme.colorScheme
    Surface(
        onClick = onClick,
        shape = RoundedCornerShape(ExpressiveCorner.Large),
        color = c.surfaceContainer,
        modifier = Modifier.fillMaxWidth().heightIn(min = 60.dp),
    ) {
        Row(
            modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Surface(
                shape = CircleShape,
                color = if (danger) c.errorContainer else c.primaryContainer,
                contentColor = if (danger) c.onErrorContainer else c.onPrimaryContainer,
                modifier = Modifier.size(40.dp),
            ) {
                Box(contentAlignment = Alignment.Center) {
                    Icon(icon, contentDescription = null, modifier = Modifier.size(20.dp))
                }
            }
            Spacer(Modifier.width(14.dp))
            Column(modifier = Modifier.weight(1f)) {
                Text(title, style = MaterialTheme.typography.titleSmall.emphasized(), color = if (danger) c.error else c.onSurface)
                Text(subtitle, style = MaterialTheme.typography.bodySmall, color = c.onSurfaceVariant)
            }
        }
    }
}

@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
private fun SketchComposerDialog(
    onDismiss: () -> Unit,
    onSend: (String) -> Unit,
) {
    val c = MaterialTheme.colorScheme
    val strokes = remember { mutableStateListOf<MutableList<Pair<Int, Int>>>() }
    var version by remember { mutableIntStateOf(0) }
    val encoded = remember(version) {
        if (strokes.isEmpty()) "" else ClRuCodec.sketchEncode(strokes.map { it.toList() }, 120).orEmpty()
    }
    AlertDialog(
        onDismissRequest = onDismiss,
        containerColor = c.surfaceContainerHigh,
        shape = RoundedCornerShape(ExpressiveCorner.ExtraLarge),
        title = { Text("Рисунок или схема", style = MaterialTheme.typography.headlineSmall) },
        text = {
            Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Canvas(
                    modifier = Modifier
                        .fillMaxWidth()
                        .aspectRatio(1f)
                        .clip(RoundedCornerShape(ExpressiveCorner.Large))
                        .background(c.surfaceContainerLowest)
                        .pointerInput(Unit) {
                            detectDragGestures(
                                onDragStart = { pos ->
                                    val x = ((pos.x / size.width) * 256f).roundToInt().coerceIn(0, 255)
                                    val y = ((pos.y / size.height) * 256f).roundToInt().coerceIn(0, 255)
                                    strokes.add(mutableListOf(x to y))
                                    version++
                                },
                                onDrag = { change, _ ->
                                    change.consume()
                                    val pos = change.position
                                    val x = ((pos.x / size.width) * 256f).roundToInt().coerceIn(0, 255)
                                    val y = ((pos.y / size.height) * 256f).roundToInt().coerceIn(0, 255)
                                    strokes.lastOrNull()?.add(x to y)
                                    version++
                                },
                            )
                        },
                ) {
                    val sx = size.width / 256f
                    val sy = size.height / 256f
                    version
                    for (st in strokes) {
                        if (st.size < 2) continue
                        val p = Path()
                        st.forEachIndexed { i, (x, y) -> if (i == 0) p.moveTo(x * sx, y * sy) else p.lineTo(x * sx, y * sy) }
                        drawPath(p, color = c.primary, style = Stroke(width = 6f, cap = StrokeCap.Round, join = StrokeJoin.Round))
                    }
                }
                val pct = (encoded.length / 120f).coerceIn(0f, 1f)
                LinearWavyProgressIndicator(progress = { pct }, modifier = Modifier.fillMaxWidth())
                Text(
                    text = if (strokes.isNotEmpty() && encoded.isEmpty()) "Слишком сложно — упростите рисунок"
                    else "Заполнено ${(pct * 100).roundToInt()}%",
                    style = MaterialTheme.typography.bodySmall.tabular(),
                    color = c.onSurfaceVariant,
                )
            }
        },
        dismissButton = {
            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                TextButton(
                    onClick = {
                        if (strokes.isNotEmpty()) {
                            strokes.removeAt(strokes.lastIndex)
                            version++
                        }
                    },
                    enabled = strokes.isNotEmpty(),
                ) {
                    Icon(CyberLinkIcons.Undo, contentDescription = null, modifier = Modifier.size(16.dp))
                    Spacer(Modifier.width(4.dp))
                    Text("Назад")
                }
                TextButton(onClick = { strokes.clear(); version++ }) { Text("Очистить") }
            }
        },
        confirmButton = {
            ExpressiveMorphButton(onClick = { if (encoded.isNotEmpty()) onSend(encoded) }, enabled = encoded.isNotEmpty()) {
                Icon(CyberLinkIcons.Send, contentDescription = null, modifier = Modifier.size(18.dp))
                Spacer(Modifier.width(6.dp))
                Text("Отправить")
            }
        },
    )
}

@Composable
private fun SosSlideSheetContent(
    onTrigger: () -> Unit,
    onCancel: () -> Unit,
) {
    val c = MaterialTheme.colorScheme
    val haptic = LocalHapticFeedback.current
    val scope = rememberCoroutineScope()
    var trackWidthPx by remember { mutableFloatStateOf(1f) }
    val dragAnim = remember { Animatable(0f) }
    val knobSize = 56.dp

    Column(
        modifier = Modifier.fillMaxWidth().padding(horizontal = 20.dp, vertical = 12.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Text("Сигнал SOS", style = MaterialTheme.typography.headlineSmall.emphasized(), color = c.error)
        Text(
            text = "Рация сама будет передавать открытый маяк SOS каждые 30 секунд (на SF7 и SF9), даже если телефон заблокируется или отключится. Его примет любая рация проекта поблизости.",
            style = MaterialTheme.typography.bodyMedium,
            color = c.onSurfaceVariant,
            textAlign = TextAlign.Center,
        )
        Box(
            modifier = Modifier
                .fillMaxWidth()
                .height(64.dp)
                .clip(CircleShape)
                .background(c.errorContainer)
                .semantics(mergeDescendants = true) {
                    contentDescription = "Активировать сигнал SOS. Проведите вправо или нажмите дважды для запуска маяка SOS"
                    onClick(label = "Запустить сигнал SOS") {
                        onTrigger()
                        true
                    }
                }
                .onSizeChanged { trackWidthPx = maxOf(1f, it.width.toFloat() - 160f) },
            contentAlignment = Alignment.CenterStart,
        ) {
            val pct = (dragAnim.value / trackWidthPx).coerceIn(0f, 1f)
            Box(
                modifier = Modifier
                    .fillMaxSize()
                    .graphicsLayer {
                        scaleX = pct
                        transformOrigin = androidx.compose.ui.graphics.TransformOrigin(0f, 0.5f)
                    }
                    .background(c.error.copy(alpha = 0.28f)),
            )
            Text(
                text = "Проведите вправо — SOS",
                style = MaterialTheme.typography.titleSmall.emphasized(),
                color = c.onErrorContainer.copy(alpha = (1f - pct * 0.7f).coerceIn(0.3f, 1f)),
                modifier = Modifier.align(Alignment.Center),
            )
            Surface(
                shape = CircleShape,
                color = c.error,
                contentColor = c.onError,
                modifier = Modifier
                    .padding(4.dp)
                    .size(knobSize)
                    .graphicsLayer { translationX = dragAnim.value }
                    .pointerInput(trackWidthPx) {
                        detectHorizontalDragGestures(
                            onHorizontalDrag = { _, delta ->
                                val next = (dragAnim.value + delta).coerceIn(0f, trackWidthPx)
                                scope.launch { dragAnim.snapTo(next) }
                            },
                            onDragEnd = {
                                if (dragAnim.value >= trackWidthPx * 0.8f) {
                                    haptic.performHapticFeedback(HapticFeedbackType.LongPress)
                                    onTrigger()
                                }
                                scope.launch { dragAnim.animateTo(0f, spring(dampingRatio = 0.78f, stiffness = 560f)) }
                            },
                            onDragCancel = {
                                scope.launch { dragAnim.animateTo(0f, spring(dampingRatio = 0.78f, stiffness = 560f)) }
                            },
                        )
                    },
            ) {
                Box(contentAlignment = Alignment.Center) {
                    Icon(CyberLinkIcons.Sos, contentDescription = "Проведите вправо — SOS", modifier = Modifier.size(26.dp))
                }
            }
        }
        TextButton(onClick = onCancel) { Text("Отмена") }
        Spacer(Modifier.height(12.dp))
    }
}

@Composable
private fun PacketPassportContent(msg: RadioMessage, state: NodeState) {
    val c = MaterialTheme.colorScheme
    val utf8Bytes = ClRuCodec.utf8Len(msg.text)
    val rows = listOf(
        "Статус" to (HumanCopy.deliveryTickDescription(false, msg) ?: msg.status.wireName),
        "Попыток" to (msg.attempts?.toString() ?: HumanCopy.NO_DATA),
        "Размер UTF-8" to "$utf8Bytes Б",
        "Дальность" to "${HumanCopy.rangeLabel(state.range)} (${HumanCopy.rangeStateLabel(state.rangeState)})",
        "ToA" to (msg.toaMs?.takeIf { it > 0 }?.let { "$it мс" } ?: HumanCopy.NO_DATA),
        "RTT" to (msg.rttMs?.takeIf { it > 0 }?.let { "$it мс" } ?: HumanCopy.NO_DATA),
        "RSSI / SNR" to if (msg.rssi != null) "${msg.rssi} dBm / ${msg.snr?.toString() ?: HumanCopy.NO_DATA} dB" else HumanCopy.NO_DATA,
        "Ratchet" to (state.ratchet?.let { "epoch ${it.epoch} · tx ${it.tx} · rx ${it.rx}" } ?: HumanCopy.NO_DATA),
    )

    Column(
        modifier = Modifier.fillMaxWidth().padding(horizontal = 20.dp, vertical = 12.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Text("Паспорт сообщения #${msg.id}", style = MaterialTheme.typography.titleLarge.emphasized())
        Surface(shape = RoundedCornerShape(ExpressiveCorner.Large), color = c.surfaceContainer) {
            Column(modifier = Modifier.padding(14.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                rows.forEach { (k, v) ->
                    Row(modifier = Modifier.fillMaxWidth()) {
                        Text(k, style = MaterialTheme.typography.bodySmall, color = c.onSurfaceVariant, modifier = Modifier.weight(1f))
                        Text(v, style = MaterialTheme.typography.labelMedium.copy(fontFamily = FontFamily.Monospace).tabular(), color = c.onSurface)
                    }
                }
            }
        }
        Spacer(Modifier.height(16.dp))
    }
}

@Composable
fun SasPairingDialog(
    sas: String,
    isPro: Boolean,
    onRespond: (Boolean) -> Unit,
) {
    val c = MaterialTheme.colorScheme
    HeroExpressiveScope {
        AlertDialog(
            onDismissRequest = {},
            containerColor = c.surfaceContainerHigh,
            shape = RoundedCornerShape(ExpressiveCorner.ExtraLarge),
            icon = { Icon(CyberLinkIcons.Lock, contentDescription = null, tint = c.secondary) },
            title = { Text("Проверка ключа шифрования", style = MaterialTheme.typography.headlineSmall) },
            text = {
                Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(12.dp), modifier = Modifier.fillMaxWidth()) {
                    SasIdenticonView(sasCode = sas)
                    Text(RfLabMath.sasPairs(sas), style = MaterialTheme.typography.headlineSmall.emphasized().tabular())
                    Text("Сравните узор и цифры с экраном второй рации", style = MaterialTheme.typography.bodyMedium, color = c.onSurfaceVariant, textAlign = TextAlign.Center)
                    if (isPro) {
                        Text("X25519 + HKDF-SHA256 · Zero-TOFU SAS $sas", style = MaterialTheme.typography.labelSmall.copy(fontFamily = FontFamily.Monospace), color = c.onSurfaceVariant)
                    }
                }
            },
            dismissButton = { TextButton(onClick = { onRespond(false) }) { Text("Отмена") } },
            confirmButton = { ExpressiveMorphButton(onClick = { onRespond(true) }) { Text("Совпадает") } },
        )
    }
}

@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun PasscodeGateScreen(
    vault: VaultState,
    isSim: Boolean,
    onUnlock: suspend (String) -> String,
    onProvision: suspend (String, String) -> String,
    onRebootSim: () -> Unit,
    onResetStand: () -> Unit = onRebootSim,
) {
    val c = MaterialTheme.colorScheme
    val scope = rememberCoroutineScope()
    val haptic = LocalHapticFeedback.current
    val reduced = LocalReducedMotion.current
    var step by remember(vault) { mutableIntStateOf(1) }
    var firstPin by remember(vault) { mutableStateOf("") }
    var digits by remember(vault, step) { mutableStateOf("") }
    var err by remember(vault, step) { mutableStateOf("") }
    val shakeOffset = remember { Animatable(0f) }

    fun triggerErrorShake() {
        haptic.performHapticFeedback(HapticFeedbackType.LongPress)
        if (!reduced) {
            scope.launch {
                shakeOffset.snapTo(24f)
                shakeOffset.animateTo(0f, spring(dampingRatio = 0.25f, stiffness = Spring.StiffnessHigh))
            }
        }
    }

    HeroExpressiveScope {
        Surface(color = c.surface, modifier = Modifier.fillMaxSize().statusBarsPadding().navigationBarsPadding()) {
            if (vault == VaultState.Zeroized) {
                Column(
                    modifier = Modifier.fillMaxSize().padding(28.dp),
                    verticalArrangement = Arrangement.Center,
                    horizontalAlignment = Alignment.CenterHorizontally,
                ) {
                    Surface(shape = CircleShape, color = c.errorContainer, contentColor = c.onErrorContainer, modifier = Modifier.size(72.dp)) {
                        Box(contentAlignment = Alignment.Center) {
                            Icon(CyberLinkIcons.Trash, contentDescription = null, modifier = Modifier.size(34.dp))
                        }
                    }
                    Spacer(Modifier.height(16.dp))
                    Text("Рация очищена", style = MaterialTheme.typography.headlineSmall.emphasized())
                    Spacer(Modifier.height(8.dp))
                    Text(
                        text = "Все секретные ключи стёрты. Перезагрузите рацию и настройте её заново.",
                        style = MaterialTheme.typography.bodyMedium,
                        color = c.onSurfaceVariant,
                        textAlign = TextAlign.Center,
                    )
                    if (isSim) {
                        Spacer(Modifier.height(20.dp))
                        ExpressiveMorphButton(onClick = onResetStand, size = ExpressiveButtonSize.Medium) {
                            Text("Сбросить стенд в боевой режим")
                        }
                        Spacer(Modifier.height(8.dp))
                        TextButton(onClick = onRebootSim) { Text("Настроить PIN с нуля") }
                    }
                }
                return@Surface
            }

            val title = when {
                vault == VaultState.Locked -> "Введите код-пароль"
                step == 1 -> "Придумайте код-пароль"
                step == 2 -> "Повторите код-пароль"
                else -> "PIN-код при принуждении"
            }
            val sub = when {
                vault == VaultState.Locked -> if (isSim) "Стенд: 1234 — обычный, 9999 — при принуждении" else "Ровно 4 цифры"
                step == 1 -> "Ровно 4 цифры. Рация спросит его при включении."
                step == 2 -> "Введите те же 4 цифры ещё раз."
                else -> "Обязательный второй PIN из 4 цифр. При его вводе рация уничтожит ключи шифрования."
            }

            fun submit(pinValue: String) {
                if (!HumanCopy.isValidPin(pinValue)) {
                    err = "Нужно ровно 4 цифры"
                    triggerErrorShake()
                    return
                }
                scope.launch {
                    if (vault == VaultState.Locked) {
                        val res = onUnlock(pinValue)
                        if (res.isNotEmpty()) {
                            err = res
                            digits = ""
                            triggerErrorShake()
                        }
                    } else {
                        when (step) {
                            1 -> { firstPin = pinValue; step = 2; digits = ""; err = "" }
                            2 -> if (pinValue != firstPin) {
                                err = "Коды не совпали — придумайте заново"
                                step = 1; firstPin = ""; digits = ""
                                triggerErrorShake()
                            } else {
                                step = 3; digits = ""; err = ""
                            }
                            else -> {
                                if (pinValue == firstPin) {
                                    err = "PIN-код при принуждении должен отличаться от обычного"
                                    digits = ""
                                    triggerErrorShake()
                                } else {
                                    val res = onProvision(firstPin, pinValue)
                                    if (res.isNotEmpty()) {
                                        err = res; digits = ""
                                        triggerErrorShake()
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .verticalScroll(rememberScrollState())
                    .padding(horizontal = 24.dp, vertical = 24.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.Center,
            ) {
                Surface(shape = CircleShape, color = c.primaryContainer, contentColor = c.onPrimaryContainer, modifier = Modifier.size(64.dp)) {
                    Box(contentAlignment = Alignment.Center) {
                        Icon(CyberLinkIcons.Lock, contentDescription = null, modifier = Modifier.size(30.dp))
                    }
                }
                Spacer(Modifier.height(16.dp))
                Text(title, style = MaterialTheme.typography.headlineSmall.emphasized(), textAlign = TextAlign.Center)
                Spacer(Modifier.height(6.dp))
                Text(sub, style = MaterialTheme.typography.bodyMedium, color = c.onSurfaceVariant, textAlign = TextAlign.Center)
                Spacer(Modifier.height(18.dp))

                // Spring-popping indicator dots (4 digits) with damped horizontal error shake
                Row(
                    horizontalArrangement = Arrangement.spacedBy(14.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    modifier = Modifier.offset { IntOffset(shakeOffset.value.roundToInt(), 0) },
                ) {
                    repeat(4) { idx ->
                        val filled = idx < digits.length
                        val sz by animateDpAsState(
                            targetValue = if (filled) 16.dp else 12.dp,
                            animationSpec = MaterialTheme.motionScheme.fastSpatialSpec(),
                            label = "pinDot",
                        )
                        Box(
                            modifier = Modifier
                                .size(sz)
                                .clip(CircleShape)
                                .background(if (filled) c.primary else c.surfaceContainerHighest),
                        )
                    }
                }
                Spacer(Modifier.height(8.dp))
                Text(err, style = MaterialTheme.typography.bodySmall, color = c.error, modifier = Modifier.heightIn(min = 20.dp))
                Spacer(Modifier.height(12.dp))

                // Morphing M3E keypad (Circle -> 18dp RoundedSquare on press using defaultEffectsSpec)
                val rows = listOf(
                    listOf("1", "2", "3"),
                    listOf("4", "5", "6"),
                    listOf("7", "8", "9"),
                    listOf("ok", "0", "del"),
                )
                Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    rows.forEach { row ->
                        Row(horizontalArrangement = Arrangement.spacedBy(20.dp)) {
                            row.forEach { k ->
                                val isFn = k.length > 1
                                val interactionSource = remember { MutableInteractionSource() }
                                val pressed by interactionSource.collectIsPressedAsState()
                                val keyCorner by animateDpAsState(
                                    targetValue = if (pressed) 18.dp else 36.dp,
                                    animationSpec = MaterialTheme.motionScheme.defaultEffectsSpec(),
                                    label = "keypadCorner",
                                )
                                Surface(
                                    onClick = {
                                        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
                                        when (k) {
                                            "del" -> { digits = digits.dropLast(1); err = "" }
                                            "ok" -> submit(digits)
                                            else -> if (digits.length < 4) { digits += k; err = "" }
                                        }
                                    },
                                    interactionSource = interactionSource,
                                    shape = RoundedCornerShape(keyCorner),
                                    color = if (k == "ok") c.primaryContainer else if (isFn) c.surface else c.surfaceContainerHigh,
                                    contentColor = if (k == "ok") c.onPrimaryContainer else c.onSurface,
                                    modifier = Modifier.size(72.dp),
                                ) {
                                    Box(contentAlignment = Alignment.Center) {
                                        when (k) {
                                            "ok" -> Icon(CyberLinkIcons.Check, contentDescription = "Готово", modifier = Modifier.size(28.dp))
                                            "del" -> Icon(CyberLinkIcons.Back, contentDescription = "Стереть", modifier = Modifier.size(26.dp))
                                            else -> Text(k, style = MaterialTheme.typography.headlineSmall.tabular())
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
fun EmptyStateCard(
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    title: String,
    subtitle: String,
    modifier: Modifier = Modifier,
) {
    val c = MaterialTheme.colorScheme
    Column(
        modifier = modifier.fillMaxSize().padding(32.dp),
        verticalArrangement = Arrangement.Center,
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Surface(shape = CircleShape, color = c.secondaryContainer, contentColor = c.onSecondaryContainer, modifier = Modifier.size(64.dp)) {
            Box(contentAlignment = Alignment.Center) {
                Icon(icon, contentDescription = null, modifier = Modifier.size(30.dp))
            }
        }
        Spacer(Modifier.height(14.dp))
        Text(title, style = MaterialTheme.typography.titleLarge.emphasized(), textAlign = TextAlign.Center)
        Spacer(Modifier.height(6.dp))
        Text(subtitle, style = MaterialTheme.typography.bodyMedium, color = c.onSurfaceVariant, textAlign = TextAlign.Center)
    }
}

@Composable
private fun RadioNodeHintDiagram(highlightLever: Boolean) {
    val c = MaterialTheme.colorScheme
    Surface(
        shape = RoundedCornerShape(ExpressiveCorner.Large),
        color = c.surfaceContainerLowest,
        border = BorderStroke(1.dp, c.outlineVariant.copy(alpha = 0.35f)),
        modifier = Modifier.size(width = 180.dp, height = 148.dp),
    ) {
        Canvas(modifier = Modifier.fillMaxSize().padding(14.dp)) {
            val w = size.width
            val h = size.height
            val bodyLeft = w * 0.28f
            val bodyTop = h * 0.24f
            val bodyW = w * 0.44f
            val bodyH = h * 0.62f
            val stroke = Stroke(width = 3f, cap = StrokeCap.Round, join = StrokeJoin.Round)
            drawLine(
                c.onSurfaceVariant,
                Offset(bodyLeft + bodyW * 0.22f, bodyTop),
                Offset(bodyLeft + bodyW * 0.22f, h * 0.04f),
                strokeWidth = 5f,
                cap = StrokeCap.Round,
            )
            drawRoundRect(
                color = if (highlightLever) c.primary else c.outlineVariant,
                topLeft = Offset(bodyLeft + bodyW * 0.62f, bodyTop - 10f),
                size = Size(bodyW * 0.24f, 12f),
                cornerRadius = CornerRadius(4f, 4f),
            )
            drawRoundRect(
                color = c.surfaceContainerHigh,
                topLeft = Offset(bodyLeft, bodyTop),
                size = Size(bodyW, bodyH),
                cornerRadius = CornerRadius(14f, 14f),
            )
            drawRoundRect(
                color = c.onSurfaceVariant,
                topLeft = Offset(bodyLeft, bodyTop),
                size = Size(bodyW, bodyH),
                cornerRadius = CornerRadius(14f, 14f),
                style = stroke,
            )
            drawRoundRect(
                color = c.primaryContainer,
                topLeft = Offset(bodyLeft + bodyW * 0.14f, bodyTop + bodyH * 0.12f),
                size = Size(bodyW * 0.72f, bodyH * 0.34f),
                cornerRadius = CornerRadius(8f, 8f),
            )
            drawRoundRect(
                color = if (!highlightLever) c.primary else c.outlineVariant.copy(alpha = 0.7f),
                topLeft = Offset(bodyLeft + bodyW * 0.14f, bodyTop + bodyH * 0.64f),
                size = Size(bodyW * 0.72f, bodyH * 0.24f),
                cornerRadius = CornerRadius(8f, 8f),
            )
            val focusCenter = if (highlightLever) {
                Offset(bodyLeft + bodyW * 0.74f, bodyTop - 4f)
            } else {
                Offset(bodyLeft + bodyW * 0.50f, bodyTop + bodyH * 0.76f)
            }
            drawCircle(color = c.primary.copy(alpha = 0.22f), radius = 24f, center = focusCenter)
            drawCircle(color = c.primary, radius = 24f, center = focusCenter, style = Stroke(width = 3f))
        }
    }
}
