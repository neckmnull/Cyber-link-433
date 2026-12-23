package com.cyberlink.app.ui

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.animateDpAsState
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.spring
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Badge
import androidx.compose.material3.BadgedBox
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.FloatingActionButtonMenu
import androidx.compose.material3.FloatingActionButtonMenuItem
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.NavigationRail
import androidx.compose.material3.NavigationRailItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.ShortNavigationBar
import androidx.compose.material3.ShortNavigationBarItem
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.ToggleFloatingActionButton
import androidx.compose.material3.ToggleFloatingActionButtonDefaults
import androidx.compose.material3.VerticalDivider
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import com.cyberlink.app.core.ChatChannel
import com.cyberlink.app.core.HumanCopy
import com.cyberlink.app.core.MsgStatus
import com.cyberlink.app.core.TransportKind
import com.cyberlink.app.core.VaultState
import com.cyberlink.app.ui.screens.AirwavesModemScreen
import com.cyberlink.app.ui.screens.ChatListPane
import com.cyberlink.app.ui.screens.ConversationPane
import com.cyberlink.app.ui.screens.FindPeersScreen
import com.cyberlink.app.ui.screens.PasscodeGateScreen
import com.cyberlink.app.ui.screens.ProLabDetailScreen
import com.cyberlink.app.ui.screens.RadioSettingsScreen
import com.cyberlink.app.ui.screens.SasPairingDialog
import com.cyberlink.app.ui.theme.CyberLinkIcons
import com.cyberlink.app.ui.theme.CyberLinkTheme
import com.cyberlink.app.ui.theme.ExpressiveConnectedGroup
import com.cyberlink.app.ui.theme.ExpressiveCorner
import com.cyberlink.app.ui.theme.ExpressiveMorphButton
import com.cyberlink.app.ui.theme.ExpressiveSettingsRow
import com.cyberlink.app.ui.theme.HeroExpressiveScope
import com.cyberlink.app.ui.theme.LocalReducedMotion
import com.cyberlink.app.ui.theme.M3TabTransitionContent
import com.cyberlink.app.ui.theme.PredictiveBackScaleBox
import com.cyberlink.app.ui.theme.SegmentedSettingsGroup
import com.cyberlink.app.ui.theme.emphasized

@OptIn(ExperimentalMaterial3Api::class, ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun CyberLinkApp(vm: CyberLinkViewModel) {
    val ui by vm.ui.collectAsState()
    val snackHostState = remember { SnackbarHostState() }
    var destination by remember { mutableStateOf(AppDestination.Chats) }
    var chatOpenedOnPhone by remember { mutableStateOf(false) }
    var activeLab by remember { mutableStateOf(ProLabPage.None) }
    var lastActiveLab by remember { mutableStateOf(ProLabPage.RfLab) }
    var showSimSheet by remember { mutableStateOf(false) }
    var fabMenuExpanded by remember { mutableStateOf(false) }
    var overlayBackProgress by remember { mutableFloatStateOf(0f) }
    var stoppedAtMs by remember { mutableLongStateOf(0L) }

    val lifecycleOwner = LocalLifecycleOwner.current
    DisposableEffect(lifecycleOwner, vm) {
        val observer = LifecycleEventObserver { _, event ->
            when (event) {
                Lifecycle.Event.ON_STOP -> stoppedAtMs = System.currentTimeMillis()
                Lifecycle.Event.ON_START -> {
                    if (stoppedAtMs > 0L) {
                        val elapsed = System.currentTimeMillis() - stoppedAtMs
                        stoppedAtMs = 0L
                        vm.onAppResumedAfterBackground(elapsed)
                    }
                }
                else -> Unit
            }
        }
        lifecycleOwner.lifecycle.addObserver(observer)
        onDispose { lifecycleOwner.lifecycle.removeObserver(observer) }
    }

    LaunchedEffect(activeLab) {
        if (activeLab != ProLabPage.None) lastActiveLab = activeLab
    }

    LaunchedEffect(vm) {
        vm.snackbars.collect { msg ->
            snackHostState.currentSnackbarData?.dismiss()
            snackHostState.showSnackbar(msg)
        }
    }

    CyberLinkTheme(
        seed = ui.prefs.themeSeed,
        darkPreference = ui.prefs.darkPref,
        pureBlackDark = ui.prefs.pureBlackDark,
        reducedMotionOverride = ui.prefs.reducedMotion,
        fontChoice = ui.prefs.fontChoice,
        textScale = ui.prefs.textScale,
        compactDensity = ui.prefs.compactDensity,
        largeTargets = ui.prefs.largeTargets,
        highContrast = ui.prefs.highContrast,
    ) {
        val state = ui.nodeState
        val c = MaterialTheme.colorScheme
        val reduced = LocalReducedMotion.current

        // Full-screen Passcode / Provisioning / Zeroized Gate
        if (state != null && state.vault != VaultState.Armed) {
            PasscodeGateScreen(
                vault = state.vault,
                isSim = ui.transportKind == TransportKind.Sim,
                onUnlock = { pin -> vm.unlockVault(pin) },
                onProvision = { p1, p2 -> vm.provisionVault(p1, p2) },
                onRebootSim = { vm.rebootSimNode() },
                onResetStand = { vm.resetSimStand() },
            )
            return@CyberLinkTheme
        }

        val unreadCount = state?.unreadCount(ui.readRxIds) ?: 0

        Column(modifier = Modifier.fillMaxSize().background(c.surface)) {
            if (ui.transportKind == TransportKind.Sim) {
                Surface(
                    color = c.tertiaryContainer,
                    contentColor = c.onTertiaryContainer,
                    modifier = Modifier
                        .fillMaxWidth()
                        .testTag("sim_honesty_banner"),
                ) {
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .statusBarsPadding()
                            .padding(horizontal = 14.dp, vertical = 6.dp),
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                    ) {
                        Icon(CyberLinkIcons.Flask, contentDescription = null, modifier = Modifier.size(16.dp))
                        Text(
                            text = HumanCopy.SIM_BANNER,
                            style = MaterialTheme.typography.labelMedium.emphasized(),
                            modifier = Modifier.weight(1f),
                        )
                    }
                }
            }

            BoxWithConstraints(modifier = Modifier.weight(1f).fillMaxWidth().background(c.surface)) {
            val isExpanded = maxWidth >= 600.dp
            val showChatOverlay = !isExpanded && destination == AppDestination.Chats && chatOpenedOnPhone
            val showLabOverlay = destination == AppDestination.Radio && activeLab != ProLabPage.None
            val hasOverlay = showChatOverlay || showLabOverlay

            val overlayDepth by animateFloatAsState(
                targetValue = if (hasOverlay) 1f else 0f,
                animationSpec = spring(dampingRatio = 0.94f, stiffness = 540f),
                label = "overlayParallaxDepth",
            )
            val effectiveDepth = (overlayDepth * (1f - overlayBackProgress)).coerceIn(0f, 1f)

            // Lift FAB smoothly when a snackbar is visible
            val snackVisible = snackHostState.currentSnackbarData != null
            val fabShiftY by animateDpAsState(
                targetValue = if (snackVisible) (-64).dp else 0.dp,
                animationSpec = MaterialTheme.motionScheme.defaultSpatialSpec(),
                label = "fabSnackLift",
            )

            // Base 4-tab Scaffold stays PERMANENTLY mounted — zero ShortNavigationBar 80dp inset jump!
            Box(
                modifier = Modifier
                    .fillMaxSize()
                    .graphicsLayer {
                        if (!reduced) {
                            translationX = -size.width * 0.20f * effectiveDepth
                        }
                    },
            ) {
                Scaffold(
                    containerColor = c.surface,
                    contentWindowInsets = WindowInsets(0, 0, 0, 0),
                    snackbarHost = {
                        if (!hasOverlay) SnackbarHost(hostState = snackHostState)
                    },
                    bottomBar = {
                        if (!isExpanded) {
                            ShortNavigationBar(
                                containerColor = c.surfaceContainer,
                                contentColor = c.onSurface,
                            ) {
                                AppDestination.entries.forEach { dest ->
                                    val selected = destination == dest
                                    val icon = when (dest) {
                                        AppDestination.Chats -> if (selected) CyberLinkIcons.ChatFilled else CyberLinkIcons.ChatOutlined
                                        AppDestination.Airwaves -> if (selected) CyberLinkIcons.AirwavesFilled else CyberLinkIcons.AirwavesOutlined
                                        AppDestination.Find -> if (selected) CyberLinkIcons.CompassFilled else CyberLinkIcons.CompassOutlined
                                        AppDestination.Radio -> if (selected) CyberLinkIcons.RadioFilled else CyberLinkIcons.RadioOutlined
                                    }
                                    ShortNavigationBarItem(
                                        selected = selected,
                                        onClick = {
                                            destination = dest
                                            chatOpenedOnPhone = false
                                            activeLab = ProLabPage.None
                                            fabMenuExpanded = false
                                        },
                                        modifier = Modifier.testTag("nav_${dest.name.lowercase()}"),
                                        icon = {
                                            if (dest == AppDestination.Chats && unreadCount > 0) {
                                                BadgedBox(badge = { Badge { Text(unreadCount.toString()) } }) {
                                                    Icon(icon, contentDescription = dest.title)
                                                }
                                            } else {
                                                Icon(icon, contentDescription = dest.title)
                                            }
                                        },
                                        label = { Text(dest.title, maxLines = 1) },
                                    )
                                }
                            }
                        }
                    },
                    floatingActionButton = {
                        if (destination == AppDestination.Chats && !chatOpenedOnPhone && state?.e2ee == true && !isExpanded) {
                            HeroExpressiveScope {
                                FloatingActionButtonMenu(
                                    expanded = fabMenuExpanded,
                                    modifier = Modifier.offset(y = fabShiftY),
                                    button = {
                                        ToggleFloatingActionButton(
                                            checked = fabMenuExpanded,
                                            onCheckedChange = { fabMenuExpanded = it },
                                            containerSize = ToggleFloatingActionButtonDefaults.containerSizeMedium(),
                                            containerCornerRadius = ToggleFloatingActionButtonDefaults.containerCornerRadiusMedium(),
                                            modifier = Modifier
                                                .testTag("chats_fab_menu")
                                                .semantics { contentDescription = "Быстрые действия" },
                                        ) {
                                            // Continuous 0..45° rotation of Plus (+ -> ×) with zero icon-swap snap
                                            Icon(
                                                imageVector = CyberLinkIcons.Plus,
                                                contentDescription = "Меню действий",
                                                modifier = Modifier
                                                    .size(28.dp)
                                                    .rotate(checkedProgress * 45f),
                                            )
                                        }
                                    },
                                ) {
                                    FloatingActionButtonMenuItem(
                                        onClick = {
                                            fabMenuExpanded = false
                                            vm.selectChannel(ChatChannel.Direct)
                                            chatOpenedOnPhone = true
                                        },
                                        text = { Text("Написать в чат") },
                                        icon = { Icon(CyberLinkIcons.Pen, contentDescription = null) },
                                    )
                                    FloatingActionButtonMenuItem(
                                        onClick = {
                                            fabMenuExpanded = false
                                            vm.selectChannel(ChatChannel.Direct)
                                            vm.sendCheckIn("ok", 2, "На связи, всё спокойно")
                                            chatOpenedOnPhone = true
                                        },
                                        text = { Text("Отметка статуса") },
                                        icon = { Icon(CyberLinkIcons.CheckIn, contentDescription = null) },
                                    )
                                    FloatingActionButtonMenuItem(
                                        onClick = {
                                            fabMenuExpanded = false
                                            destination = AppDestination.Airwaves
                                        },
                                        text = { Text("Световой и звуковой маяк") },
                                        icon = { Icon(CyberLinkIcons.Flashlight, contentDescription = null) },
                                    )
                                    FloatingActionButtonMenuItem(
                                        onClick = {
                                            fabMenuExpanded = false
                                            vm.startSos()
                                        },
                                        text = { Text("Сигнал SOS") },
                                        icon = { Icon(CyberLinkIcons.Sos, contentDescription = "Сигнал SOS") },
                                        containerColor = c.errorContainer,
                                        contentColor = c.onErrorContainer,
                                    )
                                }
                            }
                        }
                    },
                ) { innerPadding ->
                    Box(modifier = Modifier.fillMaxSize().padding(innerPadding)) {
                        Row(modifier = Modifier.fillMaxSize()) {
                            if (isExpanded) {
                                NavigationRail(containerColor = c.surfaceContainerLow) {
                                    Spacer(Modifier.height(12.dp))
                                    AppDestination.entries.forEach { dest ->
                                        val selected = destination == dest
                                        val icon = when (dest) {
                                            AppDestination.Chats -> if (selected) CyberLinkIcons.ChatFilled else CyberLinkIcons.ChatOutlined
                                            AppDestination.Airwaves -> if (selected) CyberLinkIcons.AirwavesFilled else CyberLinkIcons.AirwavesOutlined
                                            AppDestination.Find -> if (selected) CyberLinkIcons.CompassFilled else CyberLinkIcons.CompassOutlined
                                            AppDestination.Radio -> if (selected) CyberLinkIcons.RadioFilled else CyberLinkIcons.RadioOutlined
                                        }
                                        NavigationRailItem(
                                            selected = selected,
                                            onClick = {
                                                destination = dest
                                                activeLab = ProLabPage.None
                                            },
                                            icon = { Icon(icon, contentDescription = dest.title) },
                                            label = { Text(dest.title, maxLines = 1) },
                                        )
                                    }
                                }
                                VerticalDivider(color = c.outlineVariant)
                            }

                            M3TabTransitionContent(
                                targetState = destination,
                                orderOf = { it.ordinal },
                                modifier = Modifier.weight(1f).fillMaxHeight(),
                            ) { dest ->
                                when (dest) {
                                    AppDestination.Chats -> {
                                        if (isExpanded) {
                                            Row(modifier = Modifier.fillMaxSize()) {
                                                ChatListPane(
                                                    ui = ui,
                                                    vm = vm,
                                                    selectedChatOpen = true,
                                                    onOpenChannel = { ch -> vm.selectChannel(ch) },
                                                    onOpenCustomChannel = { id -> vm.selectCustomChannel(id) },
                                                    onOpenSimSheet = { showSimSheet = true },
                                                    onOpenRadioSettings = { destination = AppDestination.Radio },
                                                    modifier = Modifier.width(340.dp).fillMaxHeight(),
                                                )
                                                VerticalDivider(color = c.outlineVariant)
                                                ConversationPane(
                                                    ui = ui,
                                                    vm = vm,
                                                    showBackButton = false,
                                                    onBack = {},
                                                    onOpenFind = { destination = AppDestination.Find },
                                                    onOpenSimSheet = { showSimSheet = true },
                                                    modifier = Modifier.weight(1f).fillMaxHeight(),
                                                )
                                            }
                                        } else {
                                            ChatListPane(
                                                ui = ui,
                                                vm = vm,
                                                selectedChatOpen = false,
                                                onOpenChannel = { ch ->
                                                    vm.selectChannel(ch)
                                                    chatOpenedOnPhone = true
                                                    fabMenuExpanded = false
                                                },
                                                onOpenCustomChannel = { id ->
                                                    vm.selectCustomChannel(id)
                                                    chatOpenedOnPhone = true
                                                    fabMenuExpanded = false
                                                },
                                                onOpenSimSheet = { showSimSheet = true },
                                                onOpenRadioSettings = { destination = AppDestination.Radio },
                                            )
                                        }
                                    }
                                    AppDestination.Airwaves -> AirwavesModemScreen(ui = ui, vm = vm)
                                    AppDestination.Find -> FindPeersScreen(ui = ui, vm = vm)
                                    AppDestination.Radio -> RadioSettingsScreen(
                                        ui = ui,
                                        vm = vm,
                                        onOpenLab = { activeLab = it },
                                        onOpenSimSheet = { showSimSheet = true },
                                        onOpenDirectChat = {
                                            vm.selectChannel(ChatChannel.Direct)
                                            destination = AppDestination.Chats
                                            chatOpenedOnPhone = true
                                        },
                                    )
                                }
                            }
                        }

                        // Dismiss scrim behind expanded FAB menu
                        androidx.compose.animation.AnimatedVisibility(
                            visible = fabMenuExpanded && !hasOverlay,
                            enter = fadeIn(tween(150)),
                            exit = fadeOut(tween(120)),
                        ) {
                            Box(
                                modifier = Modifier
                                    .fillMaxSize()
                                    .background(c.scrim.copy(alpha = 0.26f))
                                    .clickable(
                                        interactionSource = remember { MutableInteractionSource() },
                                        indication = null,
                                    ) { fabMenuExpanded = false },
                            )
                        }
                    }
                }

                // Subtle depth scrim over underlying Scaffold while full-screen overlay is open
                if (effectiveDepth > 0.01f) {
                    Box(
                        modifier = Modifier
                            .fillMaxSize()
                            .background(c.scrim.copy(alpha = 0.14f * effectiveDepth)),
                    )
                }
            }

            // Full-screen GPU-layer Conversation Overlay (120 Hz spring slide, zero nav bar inset jump)
            val overlayEnter = if (reduced) fadeIn(tween(140)) else slideInHorizontally(
                animationSpec = spring<IntOffset>(dampingRatio = 0.92f, stiffness = 520f),
            ) { it }
            val overlayExit = if (reduced) fadeOut(tween(120)) else slideOutHorizontally(
                animationSpec = spring<IntOffset>(dampingRatio = 0.94f, stiffness = 560f),
            ) { it }

            androidx.compose.animation.AnimatedVisibility(
                visible = showChatOverlay,
                enter = overlayEnter,
                exit = overlayExit,
                modifier = Modifier.fillMaxSize(),
            ) {
                PredictiveBackScaleBox(
                    enabled = showChatOverlay,
                    onProgressChanged = { overlayBackProgress = it },
                    onBack = {
                        chatOpenedOnPhone = false
                        overlayBackProgress = 0f
                    },
                ) {
                    Box(modifier = Modifier.fillMaxSize()) {
                        ConversationPane(
                            ui = ui,
                            vm = vm,
                            showBackButton = true,
                            onBack = {
                                chatOpenedOnPhone = false
                                overlayBackProgress = 0f
                            },
                            onOpenFind = {
                                chatOpenedOnPhone = false
                                overlayBackProgress = 0f
                                destination = AppDestination.Find
                            },
                            onOpenSimSheet = { showSimSheet = true },
                        )
                        SnackbarHost(
                            hostState = snackHostState,
                            modifier = Modifier.align(Alignment.BottomCenter).padding(bottom = 76.dp),
                        )
                    }
                }
            }

            // Full-screen GPU-layer Pro Engineering Lab Overlay
            androidx.compose.animation.AnimatedVisibility(
                visible = showLabOverlay,
                enter = overlayEnter,
                exit = overlayExit,
                modifier = Modifier.fillMaxSize(),
            ) {
                PredictiveBackScaleBox(
                    enabled = showLabOverlay,
                    onProgressChanged = { overlayBackProgress = it },
                    onBack = {
                        activeLab = ProLabPage.None
                        overlayBackProgress = 0f
                    },
                ) {
                    Box(modifier = Modifier.fillMaxSize()) {
                        ProLabDetailScreen(
                            page = if (activeLab != ProLabPage.None) activeLab else lastActiveLab,
                            ui = ui,
                            vm = vm,
                            onBack = {
                                activeLab = ProLabPage.None
                                overlayBackProgress = 0f
                            },
                        )
                        SnackbarHost(
                            hostState = snackHostState,
                            modifier = Modifier.align(Alignment.BottomCenter).padding(bottom = 16.dp),
                        )
                    }
                }
            }

            // Live SAS Pairing Verification Dialog
            if (state != null && state.waitingSas && state.sas.isNotEmpty()) {
                SasPairingDialog(
                    sas = state.sas,
                    isPro = ui.prefs.isProMode,
                    onRespond = { confirm -> vm.respondSas(confirm) },
                )
            }

            // Compact Simulator Air-Control Bottom Sheet
            if (showSimSheet && ui.transportKind == TransportKind.Sim) {
                ModalBottomSheet(
                    onDismissRequest = { showSimSheet = false },
                    containerColor = c.surfaceContainerLow,
                    shape = RoundedCornerShape(topStart = ExpressiveCorner.ExtraLarge, topEnd = ExpressiveCorner.ExtraLarge),
                ) {
                    val n1Ant = if (ui.activeSimNode == 1) ui.nodeState?.antennaOn != false else ui.peerState?.antennaOn != false
                    val n2Ant = if (ui.activeSimNode == 2) ui.nodeState?.antennaOn != false else ui.peerState?.antennaOn != false
                    Column(
                        modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 8.dp),
                        verticalArrangement = Arrangement.spacedBy(12.dp),
                    ) {
                        Text("Стенд 433.125 МГц · Две рации", style = MaterialTheme.typography.titleLarge.emphasized())
                        ExpressiveConnectedGroup(
                            options = listOf(1, 2),
                            selected = ui.activeSimNode,
                            labelOf = { if (it == 1) "Рация #1 (Анна)" else "Рация #2 (Фёдор)" },
                            onSelect = { vm.switchToSimulator(it) },
                        )
                        SegmentedSettingsGroup(
                            items = listOf(
                                { shape ->
                                    ExpressiveSettingsRow(
                                        icon = CyberLinkIcons.RadioOutlined,
                                        title = "Антенна MTS-202 на рации #1",
                                        subtitle = if (n1Ant) "Включена — эфир открыт" else "Выключена — сообщения ждут в очереди",
                                        shape = shape,
                                        trailing = { Switch(checked = n1Ant, onCheckedChange = { vm.setSimAntenna(1, it) }) },
                                    )
                                },
                                { shape ->
                                    ExpressiveSettingsRow(
                                        icon = CyberLinkIcons.RadioOutlined,
                                        title = "Антенна MTS-202 на рации #2",
                                        subtitle = if (n2Ant) "Включена" else "Выключена",
                                        shape = shape,
                                        trailing = { Switch(checked = n2Ant, onCheckedChange = { vm.setSimAntenna(2, it) }) },
                                    )
                                },
                                { shape ->
                                    ExpressiveSettingsRow(
                                        icon = CyberLinkIcons.Alert,
                                        title = "За горой (−127 дБм)",
                                        subtitle = "Обычная дальность (SF7) теряет связь; переключите на дальнюю (SF9)",
                                        shape = shape,
                                        trailing = { Switch(checked = ui.simFarMountain, onCheckedChange = { vm.setSimFarMountain(it) }) },
                                    )
                                },
                            ),
                        )
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
                            ExpressiveMorphButton(
                                onClick = {
                                    val other = if (ui.activeSimNode == 1) 2 else 1
                                    vm.sendForSimNode(other, "Проверка с рации #$other: приём отличный!")
                                    showSimSheet = false
                                },
                                tonal = true,
                                modifier = Modifier.weight(1f),
                            ) {
                                Text("Прислать с #${if (ui.activeSimNode == 1) 2 else 1}")
                            }
                            ExpressiveMorphButton(
                                onClick = {
                                    vm.rebootSimNode(ui.activeSimNode)
                                    showSimSheet = false
                                },
                                modifier = Modifier.weight(1f),
                            ) {
                                Text("Тест PIN / Duress")
                            }
                        }
                        ExpressiveMorphButton(
                            onClick = {
                                vm.resetSimStand()
                                showSimSheet = false
                            },
                            tonal = true,
                            modifier = Modifier.fillMaxWidth(),
                        ) {
                            Icon(CyberLinkIcons.Retry, contentDescription = null, modifier = Modifier.size(18.dp))
                            Spacer(Modifier.width(8.dp))
                            Text("Сбросить стенд в боевой режим")
                        }
                        Spacer(Modifier.height(16.dp))
                    }
                }
            }
        }
        }
    }
}
