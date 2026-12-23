package com.cyberlink.app.ui.screens

import android.content.Intent
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectTransformGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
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
import androidx.compose.material3.AssistChip
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.cyberlink.app.core.AstronomicalCalc
import com.cyberlink.app.core.BarometerMath
import com.cyberlink.app.core.CompassTargetKind
import com.cyberlink.app.core.FieldMarker
import com.cyberlink.app.core.GpsPoint
import com.cyberlink.app.core.GpxExporter
import com.cyberlink.app.core.HumanCopy
import com.cyberlink.app.core.RfLabMath
import com.cyberlink.app.ui.CyberLinkViewModel
import com.cyberlink.app.ui.RadioUiState
import com.cyberlink.app.ui.theme.ConcentricCard
import com.cyberlink.app.ui.theme.CyberLinkIcons
import com.cyberlink.app.ui.theme.ExpressiveConnectedGroup
import com.cyberlink.app.ui.theme.ExpressiveCorner
import com.cyberlink.app.ui.theme.ExpressiveMorphButton
import com.cyberlink.app.ui.theme.ExpressiveSettingsRow
import com.cyberlink.app.ui.theme.HeroExpressiveScope
import com.cyberlink.app.ui.theme.LocalReducedMotion
import com.cyberlink.app.ui.theme.SegmentedSettingsGroup
import com.cyberlink.app.ui.theme.emphasized
import com.cyberlink.app.ui.theme.tabular
import java.util.Locale
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.ln
import kotlin.math.roundToInt
import kotlin.math.sin

private enum class MapTapMode(val label: String) {
    Markers("Метки"),
    Route("Маршрут"),
}

@OptIn(ExperimentalMaterial3Api::class, ExperimentalMaterial3ExpressiveApi::class, ExperimentalLayoutApi::class)
@Composable
fun FindPeersScreen(
    ui: RadioUiState,
    vm: CyberLinkViewModel,
    modifier: Modifier = Modifier,
) {
    val c = MaterialTheme.colorScheme
    val ctx = LocalContext.current
    val haptic = LocalHapticFeedback.current
    val reduced = LocalReducedMotion.current
    val state = ui.nodeState
    val me = vm.currentGps()
    val peer = vm.peerGeo()
    val peerName = vm.peerDisplayName()

    val solar = remember(me?.lat, me?.lon) {
        me?.let { AstronomicalCalc.compute(it.lat, it.lon) }
    }

    var mapScale by remember { mutableFloatStateOf(1f) }
    var mapPanX by remember { mutableFloatStateOf(0f) }
    var mapPanY by remember { mutableFloatStateOf(0f) }
    var mapTapMode by remember { mutableStateOf(MapTapMode.Markers) }
    var selectedMarkKind by remember { mutableStateOf("camp") }
    var manualAzimuth by remember { mutableFloatStateOf(0f) }
    var continuousAngle by remember { mutableFloatStateOf(0f) }
    var wasAligned by remember { mutableStateOf(false) }

    val activeTargetPoint: GpsPoint? = when (ui.compassTarget) {
        CompassTargetKind.Peer -> peer
        CompassTargetKind.Sun -> null
        CompassTargetKind.LastMarker -> ui.markers.lastOrNull()?.let { GpsPoint(it.lat, it.lon) } ?: peer
    }
    val activeTargetName = when (ui.compassTarget) {
        CompassTargetKind.Peer -> peerName
        CompassTargetKind.Sun -> "Солнце (азимут)"
        CompassTargetKind.LastMarker -> ui.markers.lastOrNull()?.let { HumanCopy.fieldMarkLabels[it.kind] ?: it.kind } ?: peerName
    }
    val bearing = when {
        ui.compassTarget == CompassTargetKind.Sun && solar != null -> solar.solarAzimuthDeg
        me != null && activeTargetPoint != null -> RfLabMath.bearingDeg(me, activeTargetPoint)
        else -> 0.0
    }
    val hasDirection = (ui.compassTarget == CompassTargetKind.Sun && solar != null) || (me != null && activeTargetPoint != null)
    val heading = ui.compassHeadingDeg?.toDouble()
    val rawRelDeg = if (heading == null) bearing else (bearing - heading + 360.0) % 360.0
    val aligned = heading != null && hasDirection && (rawRelDeg <= 6.0 || rawRelDeg >= 354.0)

    LaunchedEffect(rawRelDeg) {
        continuousAngle = RfLabMath.unwrapAngleShortestArc(continuousAngle, rawRelDeg.toFloat())
    }
    LaunchedEffect(aligned) {
        if (aligned && !wasAligned) haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
        wasAligned = aligned
    }

    val radarInf = rememberInfiniteTransition(label = "radarSweep")
    val radarDeg by radarInf.animateFloat(
        initialValue = 0f,
        targetValue = 360f,
        animationSpec = infiniteRepeatable(tween(4200, easing = LinearEasing), RepeatMode.Restart),
        label = "radarAngle",
    )

    Column(modifier = modifier.fillMaxSize().background(c.surface)) {
        TopAppBar(
            colors = TopAppBarDefaults.topAppBarColors(containerColor = c.surface),
            title = { Text("Где свои", style = MaterialTheme.typography.titleLarge.emphasized()) },
        )
        Column(
            modifier = Modifier
                .weight(1f)
                .verticalScroll(rememberScrollState())
                .padding(horizontal = 16.dp, vertical = 8.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp),
        ) {
            Row(
                modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                horizontalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                CompassTargetKind.entries.forEach { target ->
                    FilterChip(
                        selected = ui.compassTarget == target,
                        onClick = { vm.setCompassTarget(target) },
                        label = { Text(target.label, maxLines = 1) },
                        modifier = Modifier.testTag("compass_target_${target.name.lowercase()}"),
                    )
                }
            }

            HeroExpressiveScope {
                ConcentricCard(
                    containerColor = c.primaryContainer,
                    contentColor = c.onPrimaryContainer,
                    borderAlpha = 0.22f,
                ) {
                    Column(
                        modifier = Modifier.fillMaxWidth().padding(vertical = 4.dp),
                        horizontalAlignment = Alignment.CenterHorizontally,
                        verticalArrangement = Arrangement.spacedBy(10.dp),
                    ) {
                        val animatedAngle by animateFloatAsState(
                            targetValue = if (reduced) rawRelDeg.toFloat() else continuousAngle,
                            animationSpec = MaterialTheme.motionScheme.defaultSpatialSpec(),
                            label = "compassNeedle",
                        )

                        Box(modifier = Modifier.size(204.dp), contentAlignment = Alignment.Center) {
                            Canvas(modifier = Modifier.fillMaxSize()) {
                                val radius = size.minDimension / 2f - 10f
                                if (!reduced) {
                                    rotate(radarDeg) {
                                        drawArc(
                                            brush = Brush.sweepGradient(
                                                0f to Color.Transparent,
                                                0.78f to Color.Transparent,
                                                1f to c.primary.copy(alpha = 0.28f),
                                            ),
                                            startAngle = -90f,
                                            sweepAngle = 72f,
                                            useCenter = true,
                                            topLeft = Offset(center.x - radius, center.y - radius),
                                            size = androidx.compose.ui.geometry.Size(radius * 2f, radius * 2f),
                                        )
                                    }
                                }
                                drawCircle(c.onPrimaryContainer.copy(alpha = 0.25f), radius = radius, style = Stroke(width = 3f))
                                drawCircle(c.onPrimaryContainer.copy(alpha = 0.14f), radius = radius * 0.65f, style = Stroke(width = 1.5f))
                                drawCircle(c.onPrimaryContainer.copy(alpha = 0.10f), radius = radius * 0.32f, style = Stroke(width = 1.2f))

                                for (deg in 0 until 360 step 15) {
                                    val rad = deg * PI / 180.0
                                    val major = deg % 90 == 0
                                    val inner = radius - if (major) 14f else 7f
                                    drawLine(
                                        color = c.onPrimaryContainer.copy(alpha = if (major) 0.55f else 0.24f),
                                        start = Offset((center.x + inner * sin(rad)).toFloat(), (center.y - inner * cos(rad)).toFloat()),
                                        end = Offset((center.x + radius * sin(rad)).toFloat(), (center.y - radius * cos(rad)).toFloat()),
                                        strokeWidth = if (major) 3f else 1.5f,
                                        cap = StrokeCap.Round,
                                    )
                                }

                                if (me != null) {
                                    for (mk in ui.markers) {
                                        val mkDist = RfLabMath.distanceMeters(me, GpsPoint(mk.lat, mk.lon))
                                        val mkBear = RfLabMath.bearingDeg(me, GpsPoint(mk.lat, mk.lon)) - (heading ?: 0.0)
                                        val mkRad = mkBear * PI / 180.0
                                        val normR = (ln(mkDist + 10.0) / ln(6000.0)).toFloat().coerceIn(0.16f, 0.9f) * radius
                                        drawCircle(
                                            color = c.secondary,
                                            radius = 5f,
                                            center = Offset((center.x + normR * sin(mkRad)).toFloat(), (center.y - normR * cos(mkRad)).toFloat()),
                                        )
                                    }
                                }

                                if (hasDirection) {
                                    rotate(animatedAngle) {
                                        val p = Path().apply {
                                            moveTo(center.x, center.y - radius * 0.78f)
                                            lineTo(center.x + 22f, center.y + 18f)
                                            lineTo(center.x, center.y + 4f)
                                            lineTo(center.x - 22f, center.y + 18f)
                                            close()
                                        }
                                        drawPath(p, color = if (aligned) c.primary else c.error)
                                    }
                                }
                            }
                            if (heading == null) {
                                Text(
                                    text = "С",
                                    style = MaterialTheme.typography.labelLarge.emphasized(),
                                    modifier = Modifier.align(Alignment.TopCenter).padding(top = 18.dp),
                                )
                            }
                        }

                        if (ui.compassTarget == CompassTargetKind.Sun) {
                            if (solar != null) {
                                Text(
                                    text = "Солнце · ${solar.solarAzimuthDeg.roundToInt()}°",
                                    style = MaterialTheme.typography.headlineSmall.emphasized().tabular(),
                                    textAlign = TextAlign.Center,
                                )
                                Text(
                                    text = "Высота над горизонтом ${solar.solarElevationDeg.roundToInt()}° · калибровка по солнцу",
                                    style = MaterialTheme.typography.bodyMedium,
                                    textAlign = TextAlign.Center,
                                )
                            } else {
                                Text(
                                    text = "Солнце: ${HumanCopy.NO_DATA}",
                                    style = MaterialTheme.typography.titleMedium.emphasized(),
                                    textAlign = TextAlign.Center,
                                )
                                Text(
                                    text = "Для расчёта азимута солнца нужны координаты GPS",
                                    style = MaterialTheme.typography.bodySmall,
                                    textAlign = TextAlign.Center,
                                )
                            }
                        } else if (me != null && activeTargetPoint != null) {
                            val dist = RfLabMath.distanceMeters(me, activeTargetPoint)
                            Text(
                                text = "$activeTargetName — ${HumanCopy.distanceText(dist)}",
                                style = MaterialTheme.typography.headlineSmall.emphasized().tabular(),
                                textAlign = TextAlign.Center,
                            )
                            Text(
                                text = when {
                                    heading == null -> "Север вверху · азимут ${bearing.roundToInt()}°"
                                    aligned -> "Точно по курсу — идите прямо"
                                    else -> "Поворачивайте по стрелке"
                                },
                                style = MaterialTheme.typography.bodyMedium,
                                textAlign = TextAlign.Center,
                            )
                        } else {
                            Text(
                                text = if (me == null) "Нет координат GPS (${HumanCopy.NO_DATA})" else "Собеседник ещё не прислал точку",
                                style = MaterialTheme.typography.titleMedium.emphasized(),
                                textAlign = TextAlign.Center,
                            )
                            if (me != null) {
                                ExpressiveMorphButton(onClick = { vm.sendMessage("Где вы? Пришлите точку") }) {
                                    Text("Попросить точку")
                                }
                            }
                        }

                        val lvl = HumanCopy.signalLevel(state?.rssi)
                        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            Row(horizontalArrangement = Arrangement.spacedBy(3.dp), verticalAlignment = Alignment.Bottom) {
                                listOf(8.dp, 12.dp, 16.dp, 20.dp).forEachIndexed { idx, h ->
                                    Box(
                                        modifier = Modifier
                                            .width(5.dp)
                                            .height(h)
                                            .clip(RoundedCornerShape(2.dp))
                                            .background(if (idx < lvl) c.primary else c.onPrimaryContainer.copy(alpha = 0.2f)),
                                    )
                                }
                            }
                            Text(HumanCopy.signalWord(lvl), style = MaterialTheme.typography.labelLarge)
                        }

                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            ExpressiveMorphButton(onClick = { vm.toggleCompass(!ui.compassEnabled) }, tonal = true) {
                                Icon(CyberLinkIcons.CompassOutlined, contentDescription = null, modifier = Modifier.size(18.dp))
                                Spacer(Modifier.width(6.dp))
                                Text(if (ui.compassEnabled) "Выключить компас" else "Включить компас")
                            }
                            ExpressiveMorphButton(onClick = { vm.sendMyGeo() }) {
                                Icon(CyberLinkIcons.Pin, contentDescription = null, modifier = Modifier.size(18.dp))
                                Spacer(Modifier.width(6.dp))
                                Text("Моя точка")
                            }
                        }
                    }
                }
            }

            FieldSensorsAndAstroCard(
                ui = ui,
                solar = solar,
                onChangeQnh = { vm.setQnhHpa(it) },
                onSendWeather = { vm.sendWeatherReport() },
            )

            SegmentedSettingsGroup(
                items = listOf { shape ->
                    ExpressiveSettingsRow(
                        icon = CyberLinkIcons.Audio,
                        title = "Искать по силе сигнала",
                        subtitle = "Чем чаще звуковой сигнал, тем ближе собеседник",
                        shape = shape,
                        trailing = {
                            Switch(checked = ui.vcoEnabled, onCheckedChange = { vm.toggleVco(it) })
                        },
                    )
                },
            )

            // Relative coordinate grid & GPX route builder (requires real coordinates)
            val routeDistM = remember(ui.routePoints) { GpxExporter.routeDistanceMeters(ui.routePoints) }
            val hasMapCoords = me != null || peer != null || ui.markers.isNotEmpty() || ui.routePoints.isNotEmpty()

            ConcentricCard(containerColor = c.surfaceContainer) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text("Схема точек и маршруты", style = MaterialTheme.typography.titleMedium.emphasized())
                        Text(
                            text = if (!hasMapCoords) {
                                "Координаты: ${HumanCopy.NO_DATA}"
                            } else if (mapTapMode == MapTapMode.Markers) {
                                "Коснитесь поля, чтобы поставить метку «${HumanCopy.fieldMarkLabels[selectedMarkKind] ?: selectedMarkKind}»"
                            } else {
                                "Коснитесь поля, чтобы добавить точку маршрута (точек: ${ui.routePoints.size})"
                            },
                            style = MaterialTheme.typography.bodySmall,
                            color = c.onSurfaceVariant,
                        )
                    }
                    if (hasMapCoords) {
                        AssistChip(onClick = { mapScale = (mapScale * 1.4f).coerceAtMost(6f) }, label = { Text("+") })
                        Spacer(Modifier.width(4.dp))
                        AssistChip(onClick = { mapScale = (mapScale / 1.4f).coerceAtLeast(0.7f) }, label = { Text("−") })
                        Spacer(Modifier.width(4.dp))
                        AssistChip(onClick = { mapScale = 1f; mapPanX = 0f; mapPanY = 0f }, label = { Text("Сброс") })
                    }
                }

                if (hasMapCoords) {
                    ExpressiveConnectedGroup(
                        options = MapTapMode.entries,
                        selected = mapTapMode,
                        labelOf = { it.label },
                        onSelect = { mapTapMode = it },
                    )

                    val anchor = me ?: peer ?: ui.markers.firstOrNull()?.let { GpsPoint(it.lat, it.lon) } ?: ui.routePoints.first()
                    OfflineCoordCanvas(
                        anchor = anchor,
                        me = me,
                        peer = peer,
                        markers = ui.markers,
                        routePoints = ui.routePoints,
                        trail = ui.rssiTrail,
                        scale = mapScale,
                        panX = mapPanX,
                        panY = mapPanY,
                        onGesture = { zoom, dx, dy ->
                            mapScale = (mapScale * zoom).coerceIn(0.6f, 8f)
                            mapPanX += dx
                            mapPanY += dy
                        },
                        onTapCoord = { lat, lon ->
                            if (mapTapMode == MapTapMode.Markers) vm.addFieldMarkerAt(selectedMarkKind, lat, lon)
                            else vm.addRoutePoint(lat, lon)
                        },
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(260.dp)
                            .clip(RoundedCornerShape(ExpressiveCorner.Large)),
                    )

                    if (mapTapMode == MapTapMode.Markers) {
                        FlowRow(
                            horizontalArrangement = Arrangement.spacedBy(6.dp),
                            verticalArrangement = Arrangement.spacedBy(6.dp),
                        ) {
                            HumanCopy.fieldMarkLabels.forEach { (kind, label) ->
                                FilterChip(
                                    selected = selectedMarkKind == kind,
                                    onClick = {
                                        selectedMarkKind = kind
                                        vm.addFieldMarker(kind)
                                    },
                                    leadingIcon = { Icon(CyberLinkIcons.Pin, contentDescription = null, modifier = Modifier.size(16.dp)) },
                                    label = { Text(label) },
                                    modifier = Modifier.testTag("marker_chip_$kind"),
                                )
                            }
                        }
                        if (ui.markers.isNotEmpty()) {
                            Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                                ui.markers.takeLast(5).forEach { mk ->
                                    Row(verticalAlignment = Alignment.CenterVertically, modifier = Modifier.fillMaxWidth()) {
                                        Icon(CyberLinkIcons.Pin, contentDescription = null, tint = c.tertiary, modifier = Modifier.size(16.dp))
                                        Spacer(Modifier.width(6.dp))
                                        Text(
                                            text = "${HumanCopy.fieldMarkLabels[mk.kind] ?: mk.kind} · ${String.format(Locale.US, "%.4f, %.4f", mk.lat, mk.lon)}",
                                            style = MaterialTheme.typography.bodySmall.tabular(),
                                            modifier = Modifier.weight(1f),
                                        )
                                        IconButton(onClick = { vm.removeFieldMarker(mk.id) }, modifier = Modifier.size(30.dp)) {
                                            Icon(CyberLinkIcons.Trash, contentDescription = "Удалить метку", modifier = Modifier.size(16.dp))
                                        }
                                    }
                                }
                            }
                        }
                    } else {
                        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            ProMetricTile("ДИСТАНЦИЯ", if (ui.routePoints.size >= 2) HumanCopy.distanceText(routeDistM) else HumanCopy.NO_DATA, Modifier.weight(1f))
                            ProMetricTile("ТОЧЕК", "${ui.routePoints.size}", Modifier.weight(1f))
                        }
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
                            ExpressiveMorphButton(
                                onClick = {
                                    val gpx = vm.exportGpxXml()
                                    val intent = Intent(Intent.ACTION_SEND).apply {
                                        type = "application/gpx+xml"
                                        putExtra(Intent.EXTRA_SUBJECT, "CyberLink-433 Маршрут GPX")
                                        putExtra(Intent.EXTRA_TEXT, gpx)
                                    }
                                    vm.emitSnack("Маршрут GPX 1.1 подготовлен (${ui.routePoints.size} точек)")
                                    runCatching { ctx.startActivity(Intent.createChooser(intent, "Экспорт GPX 1.1")) }
                                },
                                modifier = Modifier.weight(1f).testTag("export_gpx_btn"),
                            ) {
                                Icon(CyberLinkIcons.Route, contentDescription = null, modifier = Modifier.size(18.dp))
                                Spacer(Modifier.width(6.dp))
                                Text("Экспорт GPX")
                            }
                            TextButton(onClick = { vm.undoRoutePoint() }, enabled = ui.routePoints.isNotEmpty()) { Text("Шаг назад") }
                            TextButton(onClick = { vm.clearRoute() }, enabled = ui.routePoints.isNotEmpty()) { Text("Очистить") }
                        }
                    }
                } else {
                    Text(
                        text = "Появится, когда появятся координаты GPS от телефона или собеседника.",
                        style = MaterialTheme.typography.bodySmall,
                        color = c.onSurfaceVariant,
                    )
                }
            }

            if (ui.prefs.isProMode) {
                val km = if (me != null && peer != null) RfLabMath.distanceMeters(me, peer) / 1000.0 else null
                ConcentricCard(containerColor = c.surfaceContainer) {
                    Text("Координаты UTM и затухание 433.125 МГц", style = MaterialTheme.typography.titleMedium.emphasized())
                    if (me != null) {
                        val u = RfLabMath.toUtm(me.lat, me.lon)
                        Text(
                            text = String.format(Locale.US, "Я: %.5f°N, %.5f°E · UTM %d%c %d %d", me.lat, me.lon, u.zone, u.band, u.easting, u.northing),
                            style = MaterialTheme.typography.labelSmall.copy(fontFamily = FontFamily.Monospace).tabular(),
                            color = c.onSurfaceVariant,
                        )
                    } else {
                        Text("Я: ${HumanCopy.NO_DATA}", style = MaterialTheme.typography.labelSmall, color = c.onSurfaceVariant)
                    }
                    Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        ProMetricTile("ДИСТАНЦИЯ", km?.let { String.format(Locale.US, "%.2f км", it) } ?: HumanCopy.NO_DATA, Modifier.weight(1f))
                        ProMetricTile("R1 ФРЕНЕЛЯ", km?.let { String.format(Locale.US, "%.1f м", RfLabMath.fresnelFirstZoneM(it)) } ?: HumanCopy.NO_DATA, Modifier.weight(1f))
                        ProMetricTile("FSPL", km?.let { String.format(Locale.US, "%.1f дБ", RfLabMath.fsplDb(it)) } ?: HumanCopy.NO_DATA, Modifier.weight(1f))
                    }
                }

                ConcentricCard(containerColor = c.surfaceContainer) {
                    Text("RF Foxhunt · Полярная диаграмма 360°", style = MaterialTheme.typography.titleMedium.emphasized())
                    val az = ui.compassHeadingDeg?.roundToInt() ?: manualAzimuth.roundToInt()
                    Canvas(
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(200.dp)
                            .clip(RoundedCornerShape(ExpressiveCorner.Large))
                            .background(c.surfaceContainerLowest),
                    ) {
                        val r0 = size.minDimension / 2f - 14f
                        val ringCol = c.outlineVariant.copy(alpha = 0.5f)
                        for (k in 1..4) drawCircle(ringCol, r0 * k / 4f, style = Stroke(1f))
                        for (deg in 0 until 360 step 45) {
                            val rad = deg * PI / 180.0
                            drawLine(ringCol, center, Offset((center.x + r0 * sin(rad)).toFloat(), (center.y - r0 * cos(rad)).toFloat()), 1f)
                        }
                        var best: Triple<Int, Int, Double>? = null
                        for (sample in ui.polarSamples) {
                            val rad = sample.first * PI / 180.0
                            val rr = r0 * ((sample.second + 140f) / 80f).coerceIn(0.08f, 1f)
                            drawCircle(c.primary, 5f, Offset((center.x + rr * sin(rad)).toFloat(), (center.y - rr * cos(rad)).toFloat()))
                            if (best == null || sample.second > best.second) best = sample
                        }
                        if (best != null) {
                            val rad = best.first * PI / 180.0
                            drawLine(c.error, center, Offset((center.x + r0 * sin(rad)).toFloat(), (center.y - r0 * cos(rad)).toFloat()), 3.5f, StrokeCap.Round)
                        }
                    }
                    Text("Азимут антенны: $az°", style = MaterialTheme.typography.labelLarge.tabular())
                    Slider(value = manualAzimuth, onValueChange = { manualAzimuth = it }, valueRange = 0f..359f)
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        ExpressiveMorphButton(onClick = { vm.recordPolarSample(az) }) { Text("Засечь RSSI") }
                        ExpressiveMorphButton(onClick = { vm.clearPolarSamples() }, tonal = true) { Text("Сброс") }
                    }
                }
            }

            Spacer(Modifier.height(24.dp))
        }
    }
}

@Composable
private fun FieldSensorsAndAstroCard(
    ui: RadioUiState,
    solar: AstronomicalCalc.SolarSnapshot?,
    onChangeQnh: (Double) -> Unit,
    onSendWeather: () -> Unit,
) {
    val c = MaterialTheme.colorScheme
    val s = ui.fieldSensors
    val hasBaro = s.hasRealBarometer && s.pressureHpa != null
    val altM = if (hasBaro) BarometerMath.pressureToAltitudeMeters(s.pressureHpa!!, s.qnhHpa).roundToInt() else null
    val trend = if (hasBaro) BarometerMath.weatherTrendLabel(s.pressureHpa!!) else "Барометр: ${HumanCopy.NO_DATA}"
    val magWarning = s.magneticUt != null && (s.magneticUt > 70f || s.magneticUt < 20f)

    ConcentricCard(
        containerColor = c.surfaceContainer,
        modifier = Modifier.testTag("field_sensors_card"),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Icon(CyberLinkIcons.Sun, contentDescription = null, tint = c.primary)
            Column(modifier = Modifier.weight(1f)) {
                Text("Световой день и полевые датчики", style = MaterialTheme.typography.titleMedium.emphasized())
                Text(trend, style = MaterialTheme.typography.bodySmall, color = c.onSurfaceVariant)
            }
        }

        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            ProMetricTile("ВОСХОД", solar?.sunriseHhMm ?: HumanCopy.NO_DATA, Modifier.weight(1f))
            ProMetricTile("ЗАКАТ", solar?.sunsetHhMm ?: HumanCopy.NO_DATA, Modifier.weight(1f))
            ProMetricTile("СУМЕРКИ", solar?.civilDuskHhMm ?: HumanCopy.NO_DATA, Modifier.weight(1f))
        }
        val remText = when {
            solar == null -> "Световой день: ${HumanCopy.NO_DATA} (нужны координаты GPS)"
            solar.isDaylight -> "До заката: ${solar.remainingDaylightMin / 60} ч ${solar.remainingDaylightMin % 60} мин"
            else -> "Сейчас тёмное время суток · азимут солнца ${solar.solarAzimuthDeg.roundToInt()}°"
        }
        Text(remText, style = MaterialTheme.typography.labelMedium.tabular(), color = if (solar != null) c.primary else c.onSurfaceVariant)

        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            ProMetricTile("БАРОМЕТР", if (hasBaro) "${s.pressureHpa!!.roundToInt()} гПа" else HumanCopy.NO_DATA, Modifier.weight(1f))
            ProMetricTile("ВЫСОТА", altM?.let { "$it м" } ?: HumanCopy.NO_DATA, Modifier.weight(1f))
            ProMetricTile("МАГН. ПОЛЕ", s.magneticUt?.let { "${it.roundToInt()} мкТл" } ?: HumanCopy.NO_DATA, Modifier.weight(1f))
        }
        if (magWarning) {
            Text(
                text = "Магнитная помеха рядом (${s.magneticUt!!.roundToInt()} мкТл) — уберите телефон от металла и 18650",
                style = MaterialTheme.typography.bodySmall,
                color = c.error,
            )
        }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            val luxText = s.lightLux?.let { "${it.roundToInt()} лк" } ?: HumanCopy.NO_DATA
            Text("Освещённость: $luxText", style = MaterialTheme.typography.labelSmall.tabular(), color = c.onSurfaceVariant, modifier = Modifier.weight(1f))
            if (hasBaro) {
                Text("База ${s.qnhHpa.roundToInt()} гПа", style = MaterialTheme.typography.labelSmall.tabular(), color = c.onSurfaceVariant)
            }
        }
        if (hasBaro) {
            Slider(
                value = s.qnhHpa.toFloat(),
                onValueChange = { onChangeQnh(it.toDouble()) },
                valueRange = 980f..1040f,
            )
            ExpressiveMorphButton(onClick = onSendWeather, tonal = true, modifier = Modifier.fillMaxWidth()) {
                Icon(CyberLinkIcons.Weather, contentDescription = null, modifier = Modifier.size(18.dp))
                Spacer(Modifier.width(8.dp))
                Text("Отправить метеосводку в чат")
            }
        }
    }
}

@Composable
private fun OfflineCoordCanvas(
    anchor: GpsPoint,
    me: GpsPoint?,
    peer: GpsPoint?,
    markers: List<FieldMarker>,
    routePoints: List<GpsPoint>,
    trail: List<Triple<Double, Double, Int>>,
    scale: Float,
    panX: Float,
    panY: Float,
    onGesture: (Float, Float, Float) -> Unit,
    onTapCoord: (Double, Double) -> Unit,
    modifier: Modifier = Modifier,
) {
    val c = MaterialTheme.colorScheme
    val centerLat = anchor.lat
    val centerLon = anchor.lon
    val cosLat = cos(Math.toRadians(centerLat)).coerceAtLeast(0.01)

    Canvas(
        modifier = modifier
            .background(c.surfaceContainerLowest)
            .pointerInput(scale, panX, panY, centerLat, centerLon) {
                detectTransformGestures { _, pan, zoom, _ ->
                    onGesture(zoom, pan.x, pan.y)
                }
            }
            .pointerInput(scale, panX, panY, centerLat, centerLon) {
                detectTapGestures { offset ->
                    val pxPerDeg = minOf(size.width, size.height) * 45f * scale
                    val lon = centerLon + (offset.x - size.width / 2f - panX) / (cosLat * pxPerDeg)
                    val lat = centerLat - (offset.y - size.height / 2f - panY) / pxPerDeg
                    if (GpsPoint.isValidCoord(lat, lon)) onTapCoord(lat, lon)
                }
            },
    ) {
        fun project(lat: Double, lon: Double): Offset {
            val pxPerDeg = size.minDimension * 45f * scale
            val x = size.width / 2f + ((lon - centerLon) * cosLat * pxPerDeg).toFloat() + panX
            val y = size.height / 2f - ((lat - centerLat) * pxPerDeg).toFloat() + panY
            return Offset(x, y)
        }

        val gridCol = c.outlineVariant.copy(alpha = 0.35f)
        for (i in 1..5) {
            drawLine(gridCol, Offset(0f, size.height * i / 6f), Offset(size.width, size.height * i / 6f), 1f)
            drawLine(gridCol, Offset(size.width * i / 6f, 0f), Offset(size.width * i / 6f, size.height), 1f)
        }

        if (trail.size >= 2) {
            val tp = Path()
            trail.forEachIndexed { idx, (lat, lon, _) ->
                val pt = project(lat, lon)
                if (idx == 0) tp.moveTo(pt.x, pt.y) else tp.lineTo(pt.x, pt.y)
            }
            drawPath(tp, color = c.primary.copy(alpha = 0.55f), style = Stroke(width = 3f, cap = StrokeCap.Round))
        }

        if (routePoints.size >= 2) {
            val rp = Path()
            routePoints.forEachIndexed { idx, p ->
                val pt = project(p.lat, p.lon)
                if (idx == 0) rp.moveTo(pt.x, pt.y) else rp.lineTo(pt.x, pt.y)
            }
            drawPath(rp, color = c.primary, style = Stroke(width = 4f, cap = StrokeCap.Round))
        }
        for (p in routePoints) {
            val pt = project(p.lat, p.lon)
            drawCircle(c.onPrimary, radius = 7f, center = pt)
            drawCircle(c.primary, radius = 4.5f, center = pt)
        }

        if (me != null && peer != null) {
            drawLine(
                color = c.tertiary,
                start = project(me.lat, me.lon),
                end = project(peer.lat, peer.lon),
                strokeWidth = 2.5f,
                pathEffect = PathEffect.dashPathEffect(floatArrayOf(10f, 6f)),
            )
        }

        for (mk in markers) {
            val pt = project(mk.lat, mk.lon)
            drawCircle(c.tertiary.copy(alpha = 0.28f), radius = 14f, center = pt)
            drawCircle(c.tertiary, radius = 6.5f, center = pt)
        }

        if (peer != null) {
            val pt = project(peer.lat, peer.lon)
            drawCircle(c.error.copy(alpha = 0.25f), radius = 18f, center = pt)
            drawCircle(c.error, radius = 8f, center = pt)
        }

        if (me != null) {
            val pt = project(me.lat, me.lon)
            drawCircle(c.primary.copy(alpha = 0.25f), radius = 18f, center = pt)
            drawCircle(c.primary, radius = 8f, center = pt)
        }
    }
}

@Composable
fun ProMetricTile(label: String, value: String, modifier: Modifier = Modifier) {
    val c = MaterialTheme.colorScheme
    Surface(
        shape = RoundedCornerShape(ExpressiveCorner.Large),
        color = c.surfaceContainerHigh,
        modifier = modifier,
    ) {
        Column(modifier = Modifier.padding(horizontal = 10.dp, vertical = 10.dp), verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text(label, style = MaterialTheme.typography.labelSmall, color = c.onSurfaceVariant, maxLines = 1)
            Text(value, style = MaterialTheme.typography.titleMedium.emphasized().tabular(), color = c.onSurface, maxLines = 1)
        }
    }
}
