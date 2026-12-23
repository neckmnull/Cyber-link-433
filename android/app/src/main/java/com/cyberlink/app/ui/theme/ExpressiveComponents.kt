package com.cyberlink.app.ui.theme

import android.graphics.Matrix
import androidx.activity.compose.PredictiveBackHandler
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.SizeTransform
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.CubicBezierEasing
import androidx.compose.animation.core.animateDpAsState
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.spring
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.scaleIn
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.ButtonGroupDefaults
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialShapes
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.ToggleButton
import androidx.compose.material3.ToggleButtonShapes
import androidx.compose.material3.minimumInteractiveComponentSize
import androidx.compose.material3.toShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.State
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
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
import androidx.compose.ui.graphics.Outline
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.asComposePath
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import androidx.graphics.shapes.Morph
import androidx.graphics.shapes.RoundedPolygon
import androidx.graphics.shapes.toPath
import com.cyberlink.app.core.HumanCopy
import com.cyberlink.app.core.MsgStatus
import com.cyberlink.app.core.RadioMessage
import com.cyberlink.app.core.RfLabMath
import kotlinx.coroutines.launch
import kotlin.coroutines.cancellation.CancellationException

/** Material 3 standard and emphasized easing curves. */
val M3Emphasized = CubicBezierEasing(0.2f, 0f, 0f, 1f)
val M3EmphasizedDecelerate = CubicBezierEasing(0.05f, 0.7f, 0.1f, 1f)
val M3EmphasizedAccelerate = CubicBezierEasing(0.3f, 0f, 0.8f, 0.15f)
val M3StandardDecelerate = CubicBezierEasing(0f, 0f, 0f, 1f)

/**
 * Centered, recomposition-free M3 Expressive Morph shape:
 * reads [progressState] inside [createOutline] (draw phase only), scales normalized
 * MaterialShapes vertices to [size], and centers the path via `size.center - bounds.center`
 * (matching official MaterialShapes.toShape() centering).
 */
class MorphPolygonShape(
    private val morph: Morph,
    private val progressState: State<Float>,
    private val rotationState: State<Float>? = null,
) : Shape {
    override fun createOutline(size: Size, layoutDirection: LayoutDirection, density: Density): Outline {
        val androidPath = morph.toPath(progressState.value.coerceIn(0f, 1f))
        val mat = Matrix().apply {
            setScale(size.width, size.height)
            val rot = rotationState?.value ?: 0f
            if (rot != 0f) postRotate(rot, size.width * 0.5f, size.height * 0.5f)
        }
        androidPath.transform(mat)
        val composePath = androidPath.asComposePath()
        val bounds = composePath.getBounds()
        composePath.translate(
            Offset(
                x = size.width * 0.5f - bounds.center.x,
                y = size.height * 0.5f - bounds.center.y,
            )
        )
        return Outline.Generic(composePath)
    }
}

/**
 * 120 Hz zero-blank-flash M3 Tab transition:
 * overlapping 180ms fade + subtle 18dp directional spring slide (`SizeTransform(clip = false)`).
 * Eliminates the 158ms black gap of sequential fade-through on top-level tabs.
 */
@Composable
fun <T> M3TabTransitionContent(
    targetState: T,
    orderOf: (T) -> Int,
    modifier: Modifier = Modifier,
    label: String = "M3TabTransition",
    content: @Composable (T) -> Unit,
) {
    val reduced = LocalReducedMotion.current
    val density = LocalDensity.current
    val slidePx = remember(density) { with(density) { 18.dp.roundToPx() } }
    AnimatedContent(
        targetState = targetState,
        modifier = modifier,
        transitionSpec = {
            if (reduced) {
                (fadeIn(tween(110)) togetherWith fadeOut(tween(90)))
                    .using(SizeTransform(clip = false))
            } else {
                val dir = if (orderOf(targetState) >= orderOf(initialState)) 1 else -1
                val enterSlide = spring<IntOffset>(dampingRatio = 0.94f, stiffness = 750f)
                val exitSlide = spring<IntOffset>(dampingRatio = 0.96f, stiffness = 850f)
                (fadeIn(tween(durationMillis = 180, easing = M3EmphasizedDecelerate)) +
                    slideInHorizontally(enterSlide) { dir * slidePx })
                    .togetherWith(
                        fadeOut(tween(durationMillis = 140, easing = M3EmphasizedAccelerate)) +
                            slideOutHorizontally(exitSlide) { -dir * slidePx }
                    )
                    .using(SizeTransform(clip = false))
            }
        },
        label = label,
    ) { state ->
        content(state)
    }
}

/**
 * Overlapping M3 Fade Through (zero dark flash, SizeTransform(clip = false)).
 * Automatically degrades to a crisp 110ms opacity crossfade when Reduced Motion is active.
 */
@Composable
fun <T> M3FadeThroughContent(
    targetState: T,
    modifier: Modifier = Modifier,
    label: String = "M3FadeThrough",
    content: @Composable (T) -> Unit,
) {
    val reduced = LocalReducedMotion.current
    AnimatedContent(
        targetState = targetState,
        modifier = modifier,
        transitionSpec = {
            if (reduced) {
                (fadeIn(tween(110)) togetherWith fadeOut(tween(90)))
                    .using(SizeTransform(clip = false))
            } else {
                (fadeIn(tween(durationMillis = 200, easing = M3EmphasizedDecelerate)) +
                    scaleIn(tween(durationMillis = 220, easing = M3EmphasizedDecelerate), initialScale = 0.96f))
                    .togetherWith(fadeOut(tween(durationMillis = 130, easing = M3EmphasizedAccelerate)))
                    .using(SizeTransform(clip = false))
            }
        },
        label = label,
    ) { state ->
        content(state)
    }
}

/**
 * M3 Shared Axis X (overlapping spring slide + fade, SizeTransform(clip = false)).
 */
@Composable
fun <T> M3SharedAxisXContent(
    targetState: T,
    forward: Boolean,
    modifier: Modifier = Modifier,
    label: String = "M3SharedAxisX",
    content: @Composable (T) -> Unit,
) {
    val reduced = LocalReducedMotion.current
    val dir = if (forward) 1 else -1
    AnimatedContent(
        targetState = targetState,
        modifier = modifier,
        transitionSpec = {
            if (reduced) {
                (fadeIn(tween(110)) togetherWith fadeOut(tween(90)))
                    .using(SizeTransform(clip = false))
            } else {
                val slideSpec = spring<IntOffset>(dampingRatio = 0.92f, stiffness = 620f)
                (fadeIn(tween(200, easing = M3EmphasizedDecelerate)) +
                    slideInHorizontally(slideSpec) { dir * (it / 7).coerceIn(36, 96) })
                    .togetherWith(
                        fadeOut(tween(140, easing = M3EmphasizedAccelerate)) +
                            slideOutHorizontally(slideSpec) { -dir * (it / 7).coerceIn(36, 96) }
                    )
                    .using(SizeTransform(clip = false))
            }
        },
        label = label,
    ) { state ->
        content(state)
    }
}

/**
 * Android 14+ Predictive Back preview wrapper:
 * 1:1 finger tracking via Animatable.snapTo(), spring snap-back on cancel, and live [onProgressChanged]
 * callback so underlying Scaffold parallax reverses smoothly beneath the shrinking overlay.
 */
@Composable
fun PredictiveBackScaleBox(
    enabled: Boolean,
    onBack: () -> Unit,
    modifier: Modifier = Modifier,
    onProgressChanged: (Float) -> Unit = {},
    content: @Composable () -> Unit,
) {
    val reduced = LocalReducedMotion.current
    val scope = rememberCoroutineScope()
    val backAnim = remember { Animatable(0f) }
    var swipeEdge by remember { mutableFloatStateOf(1f) }

    LaunchedEffect(enabled) {
        if (enabled) {
            backAnim.snapTo(0f)
            onProgressChanged(0f)
        }
    }

    PredictiveBackHandler(enabled = enabled) { progressFlow ->
        try {
            progressFlow.collect { event ->
                val p = M3StandardDecelerate.transform(event.progress.coerceIn(0f, 1f))
                swipeEdge = if (event.swipeEdge == 0) 1f else -1f
                backAnim.snapTo(p)
                onProgressChanged(p)
            }
            onProgressChanged(0f)
            onBack()
        } catch (_: CancellationException) {
            scope.launch {
                backAnim.animateTo(0f, spring(dampingRatio = 0.85f, stiffness = 600f)) {
                    onProgressChanged(value)
                }
                onProgressChanged(0f)
            }
        }
    }

    Box(
        modifier = modifier
            .fillMaxSize()
            .graphicsLayer {
                val p = if (reduced) 0f else backAnim.value
                val sc = 1f - 0.10f * p
                scaleX = sc
                scaleY = sc
                translationX = swipeEdge * 22f * p
                shape = RoundedCornerShape((28f * p).dp)
                clip = p > 0.005f
            },
    ) {
        content()
    }
}

enum class ExpressiveButtonSize(val height: Dp, val horizontalPadding: Dp, val restCorner: Dp, val pressedCorner: Dp) {
    Small(40.dp, 16.dp, 20.dp, ExpressiveCorner.Small),
    Medium(56.dp, 24.dp, 28.dp, ExpressiveCorner.Medium),
}

/**
 * M3 Expressive button: fully pill at rest, morphs to small/medium corner radius on press
 * using defaultEffectsSpec (critically damped, zero bounce).
 */
@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun ExpressiveMorphButton(
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    tonal: Boolean = false,
    danger: Boolean = false,
    size: ExpressiveButtonSize = ExpressiveButtonSize.Small,
    content: @Composable RowScope.() -> Unit,
) {
    val interactionSource = remember { MutableInteractionSource() }
    val pressed by interactionSource.collectIsPressedAsState()
    val reduced = LocalReducedMotion.current
    val corner by animateDpAsState(
        targetValue = if (pressed) size.pressedCorner else size.restCorner,
        animationSpec = MaterialTheme.motionScheme.defaultEffectsSpec(),
        label = "btnPressCorner",
    )
    val scaleState = animateFloatAsState(
        targetValue = if (pressed && !reduced) 0.97f else 1f,
        animationSpec = MaterialTheme.motionScheme.fastSpatialSpec(),
        label = "btnPressScale",
    )
    val shape = RoundedCornerShape(corner)
    val pad = PaddingValues(horizontal = size.horizontalPadding, vertical = 0.dp)
    val pressMod = modifier
        .heightIn(min = size.height)
        .minimumInteractiveComponentSize()
        .graphicsLayer {
            scaleX = scaleState.value
            scaleY = scaleState.value
        }
    if (tonal) {
        FilledTonalButton(
            onClick = onClick,
            modifier = pressMod,
            enabled = enabled,
            shape = shape,
            contentPadding = pad,
            interactionSource = interactionSource,
            content = content,
        )
    } else {
        val colors = if (danger) {
            ButtonDefaults.buttonColors(
                containerColor = MaterialTheme.colorScheme.error,
                contentColor = MaterialTheme.colorScheme.onError,
            )
        } else {
            ButtonDefaults.buttonColors()
        }
        Button(
            onClick = onClick,
            modifier = pressMod,
            enabled = enabled,
            shape = shape,
            colors = colors,
            contentPadding = pad,
            interactionSource = interactionSource,
            content = content,
        )
    }
}

/** Connected M3 Expressive ToggleButton group using GPU graphicsLayer press feedback (zero layout reflow jitter). */
@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun <T> ExpressiveConnectedGroup(
    options: List<T>,
    selected: T,
    labelOf: (T) -> String,
    onSelect: (T) -> Unit,
    modifier: Modifier = Modifier,
) {
    val reduced = LocalReducedMotion.current
    Row(
        modifier = modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(ButtonGroupDefaults.ConnectedSpaceBetween),
    ) {
        options.forEachIndexed { index, option ->
            val interactionSource = remember { MutableInteractionSource() }
            val pressed by interactionSource.collectIsPressedAsState()
            val scaleState = animateFloatAsState(
                targetValue = if (pressed && !reduced) 0.96f else 1f,
                animationSpec = MaterialTheme.motionScheme.fastSpatialSpec(),
                label = "btnGroupPressScale",
            )
            val shapes: ToggleButtonShapes = when {
                options.size == 1 -> ButtonGroupDefaults.connectedLeadingButtonShapes()
                index == 0 -> ButtonGroupDefaults.connectedLeadingButtonShapes()
                index == options.lastIndex -> ButtonGroupDefaults.connectedTrailingButtonShapes()
                else -> ButtonGroupDefaults.connectedMiddleButtonShapes()
            }
            ToggleButton(
                checked = option == selected,
                onCheckedChange = { onSelect(option) },
                modifier = Modifier
                    .weight(1f)
                    .minimumInteractiveComponentSize()
                    .graphicsLayer {
                        scaleX = scaleState.value
                        scaleY = scaleState.value
                    }
                    .semantics { role = Role.RadioButton },
                shapes = shapes,
                interactionSource = interactionSource,
                contentPadding = PaddingValues(horizontal = 8.dp, vertical = 8.dp),
            ) {
                Text(
                    text = labelOf(option),
                    style = MaterialTheme.typography.labelLarge,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
        }
    }
}

/**
 * Segmented settings list container shape: 20dp outer corners, 4dp inner corners, 2dp gap.
 */
fun segmentedRowShape(index: Int, count: Int): RoundedCornerShape {
    val outer = ExpressiveCorner.LargeIncreased
    val inner = ExpressiveCorner.ExtraSmall
    val top = if (index == 0) outer else inner
    val bottom = if (index == count - 1) outer else inner
    return RoundedCornerShape(topStart = top, topEnd = top, bottomStart = bottom, bottomEnd = bottom)
}

@Composable
fun SegmentedSettingsGroup(
    title: String? = null,
    modifier: Modifier = Modifier,
    items: List<@Composable (RoundedCornerShape) -> Unit>,
) {
    Column(modifier = modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(2.dp)) {
        if (title != null) {
            Text(
                text = title,
                modifier = Modifier.padding(start = 16.dp, top = 8.dp, bottom = 6.dp),
                style = MaterialTheme.typography.labelLarge.emphasized(),
                color = MaterialTheme.colorScheme.primary,
            )
        }
        items.forEachIndexed { idx, rowContent ->
            rowContent(segmentedRowShape(idx, items.size))
        }
    }
}

@Composable
fun ExpressiveSettingsRow(
    icon: ImageVector,
    title: String,
    shape: RoundedCornerShape,
    subtitle: String? = null,
    danger: Boolean = false,
    trailing: (@Composable () -> Unit)? = null,
    onClick: (() -> Unit)? = null,
) {
    val colors = MaterialTheme.colorScheme
    Surface(
        modifier = Modifier
            .fillMaxWidth()
            .heightIn(min = 60.dp)
            .clip(shape)
            .then(if (onClick != null) Modifier.clickable(onClick = onClick) else Modifier),
        shape = shape,
        color = colors.surfaceContainer,
        contentColor = colors.onSurface,
    ) {
        Row(
            modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Surface(
                modifier = Modifier.size(40.dp),
                shape = CircleShape,
                color = if (danger) colors.errorContainer else colors.secondaryContainer,
                contentColor = if (danger) colors.onErrorContainer else colors.onSecondaryContainer,
            ) {
                Box(contentAlignment = Alignment.Center) {
                    Icon(icon, contentDescription = null, modifier = Modifier.size(22.dp))
                }
            }
            Spacer(Modifier.width(14.dp))
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text = title,
                    style = MaterialTheme.typography.bodyLarge,
                    color = if (danger) colors.error else colors.onSurface,
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis,
                )
                if (!subtitle.isNullOrBlank()) {
                    Text(
                        text = subtitle,
                        style = MaterialTheme.typography.bodySmall,
                        color = colors.onSurfaceVariant,
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
            if (trailing != null) {
                Spacer(Modifier.width(12.dp))
                trailing()
            } else if (onClick != null) {
                Spacer(Modifier.width(8.dp))
                Icon(
                    CyberLinkIcons.ChevronRight,
                    contentDescription = null,
                    tint = colors.onSurfaceVariant,
                    modifier = Modifier.size(20.dp),
                )
            }
        }
    }
}

/** M3 Expressive MaterialShapes morphing avatar (Cookie9Sided / Clover8Leaf / Gem / Sunny). */
@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun PeerAvatar(
    initials: String,
    seedIndex: Int = 0,
    size: Dp = 48.dp,
    active: Boolean = false,
) {
    val c = MaterialTheme.colorScheme
    val reduced = LocalReducedMotion.current
    val (bg, fg) = when (seedIndex % 4) {
        0 -> c.primaryContainer to c.onPrimaryContainer
        1 -> c.tertiaryContainer to c.onTertiaryContainer
        2 -> c.secondaryContainer to c.onSecondaryContainer
        else -> c.errorContainer to c.onErrorContainer
    }
    val basePoly: RoundedPolygon = remember(seedIndex) {
        when (seedIndex % 4) {
            0 -> MaterialShapes.Cookie9Sided
            1 -> MaterialShapes.Clover8Leaf
            2 -> MaterialShapes.Gem
            else -> MaterialShapes.Sunny
        }
    }
    val activePoly: RoundedPolygon = remember(seedIndex) {
        when (seedIndex % 4) {
            0 -> MaterialShapes.SoftBurst
            1 -> MaterialShapes.Circle
            2 -> MaterialShapes.Cookie6Sided
            else -> MaterialShapes.SoftBurst
        }
    }
    val morph = remember(basePoly, activePoly) { Morph(basePoly, activePoly) }
    val progressState = animateFloatAsState(
        targetValue = if (active && !reduced) 1f else 0f,
        animationSpec = MaterialTheme.motionScheme.fastSpatialSpec(),
        label = "avatarMorph",
    )
    val shape = remember(morph, progressState) { MorphPolygonShape(morph, progressState) }
    Surface(
        modifier = Modifier.size(size),
        shape = shape,
        color = bg,
        contentColor = fg,
    ) {
        Box(contentAlignment = Alignment.Center) {
            Text(
                text = initials,
                style = if (size >= 72.dp) MaterialTheme.typography.headlineMedium.emphasized()
                else MaterialTheme.typography.titleMedium.emphasized(),
            )
        }
    }
}

/** Concentric M3E tonal card with subtle 1dp hairline outline so dark/AMOLED surfaces never bleed. */
@Composable
fun ConcentricCard(
    modifier: Modifier = Modifier,
    containerColor: Color = MaterialTheme.colorScheme.surfaceContainer,
    contentColor: Color = MaterialTheme.colorScheme.onSurface,
    cornerRadius: Dp = ExpressiveCorner.ExtraLarge,
    borderAlpha: Float = 0.28f,
    content: @Composable ColumnScope.() -> Unit,
) {
    Surface(
        modifier = modifier.fillMaxWidth(),
        shape = RoundedCornerShape(cornerRadius),
        color = containerColor,
        contentColor = contentColor,
        border = BorderStroke(1.dp, MaterialTheme.colorScheme.outlineVariant.copy(alpha = borderAlpha)),
    ) {
        Column(modifier = Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp), content = content)
    }
}

/** Animated delivery state tick (Clock -> Check -> DoubleCheck -> Alert) with TalkBack descriptions. */
@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun AnimatedDeliveryTick(outbox: Boolean, msg: RadioMessage?, tint: Color) {
    val key = when {
        outbox -> 0
        msg == null || msg.status == MsgStatus.Rx || msg.status == MsgStatus.SosRx -> -1
        msg.status == MsgStatus.TxAck -> 2
        msg.status == MsgStatus.TxFail -> 3
        msg.status == MsgStatus.SosTx -> 4
        msg.status == MsgStatus.Unknown -> 5
        msg.queueReason.isNotEmpty() -> 0
        else -> 1
    }
    if (key < 0) return
    val description = HumanCopy.deliveryTickDescription(outbox, msg)
    val reduced = LocalReducedMotion.current
    AnimatedContent(
        targetState = key,
        transitionSpec = {
            if (reduced) {
                fadeIn(tween(100)).togetherWith(fadeOut(tween(80)))
            } else {
                (fadeIn(tween(140)) + scaleIn(tween(180, easing = M3EmphasizedDecelerate), initialScale = 0.72f))
                    .togetherWith(fadeOut(tween(90)))
            }
        },
        label = "deliveryTick",
    ) { st ->
        val icon = when (st) {
            0 -> CyberLinkIcons.Clock
            1 -> CyberLinkIcons.Check
            2 -> CyberLinkIcons.DoubleCheck
            4 -> CyberLinkIcons.Sos
            else -> CyberLinkIcons.Alert
        }
        Icon(icon, contentDescription = description, tint = tint, modifier = Modifier.size(16.dp))
    }
}

/** Interactive Material You palette swatch card showing 3 concentric tonal circles + selection badge. */
@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun ThemePaletteSwatchCard(
    seed: ThemeSeed,
    selected: Boolean,
    dark: Boolean,
    enabled: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val c = MaterialTheme.colorScheme
    val preview = remember(seed, dark) { staticColorSchemeFor(seed, dark) }
    val borderCol by animateColorAsState(
        targetValue = if (selected) c.primary else c.outlineVariant.copy(alpha = 0.35f),
        animationSpec = MaterialTheme.motionScheme.fastEffectsSpec(),
        label = "swatchBorder",
    )
    val bgCol by animateColorAsState(
        targetValue = if (selected) c.secondaryContainer else c.surfaceContainerHigh,
        animationSpec = MaterialTheme.motionScheme.fastEffectsSpec(),
        label = "swatchBg",
    )
    Surface(
        onClick = { if (enabled) onClick() },
        enabled = enabled,
        shape = RoundedCornerShape(ExpressiveCorner.LargeIncreased),
        color = bgCol,
        border = BorderStroke(if (selected) 2.dp else 1.dp, borderCol),
        modifier = modifier.heightIn(min = 84.dp),
    ) {
        Column(
            modifier = Modifier.padding(horizontal = 12.dp, vertical = 10.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
            horizontalAlignment = Alignment.Start,
        ) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                Box(
                    modifier = Modifier
                        .size(30.dp)
                        .clip(MaterialShapes.Cookie9Sided.toShape())
                        .background(preview.primary),
                    contentAlignment = Alignment.Center,
                ) {
                    if (selected) {
                        Icon(CyberLinkIcons.Check, contentDescription = null, tint = preview.onPrimary, modifier = Modifier.size(16.dp))
                    }
                }
                Box(modifier = Modifier.size(16.dp).clip(CircleShape).background(preview.primaryContainer))
                Box(modifier = Modifier.size(16.dp).clip(CircleShape).background(preview.tertiary))
            }
            Text(
                text = seed.title,
                style = MaterialTheme.typography.labelLarge.emphasized(),
                color = if (selected) c.onSecondaryContainer else c.onSurface,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
    }
}

/** 6x6 deterministic 4-tone SAS Identicon rendered in current Material You tonal palette. */
@Composable
fun SasIdenticonView(
    sasCode: String,
    modifier: Modifier = Modifier.size(156.dp),
) {
    val c = MaterialTheme.colorScheme
    val palette = listOf(
        c.surfaceContainerHighest,
        c.secondaryContainer,
        c.primary,
        c.tertiary,
    )
    val grid = remember(sasCode) { RfLabMath.identiconGrid(sasCode) }
    Surface(
        modifier = modifier.aspectRatio(1f),
        shape = RoundedCornerShape(ExpressiveCorner.Large),
        color = c.surfaceContainerLowest,
    ) {
        Canvas(modifier = Modifier.fillMaxSize().padding(8.dp)) {
            val cell = size.minDimension / 6f
            val gap = cell * 0.1f
            val r = CornerRadius(cell * 0.22f, cell * 0.22f)
            for (y in 0 until 6) {
                for (x in 0 until 6) {
                    drawRoundRect(
                        color = palette[grid[y][x] and 3],
                        topLeft = Offset(x * cell + gap / 2f, y * cell + gap / 2f),
                        size = Size(cell - gap, cell - gap),
                        cornerRadius = r,
                    )
                }
            }
        }
    }
}
