package com.ps2recomp.sdk

import android.app.Activity
import android.content.Intent
import android.content.res.ColorStateList
import android.content.res.Configuration
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Bundle
import android.os.ParcelFileDescriptor
import android.provider.OpenableColumns
import android.text.Spannable
import android.text.SpannableStringBuilder
import android.text.style.ForegroundColorSpan
import android.view.Gravity
import android.view.View
import android.widget.HorizontalScrollView
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import java.io.File
import java.util.concurrent.Executors

/**
 * PS2 ELF Recomp SDK — Android DeX / Console UI (v0.6.9).
 * Matte obsidian charcoal + warm amber-gold console studio theme.
 * Fixes AppCompatButton tab-text clipping by using crisp TextView pill tabs,
 * adds a left hardware telemetry rail on wide screens (Samsung DeX),
 * and applies lightweight syntax highlighting to R5900 disassembly and C++20 output.
 */
class MainActivity : AppCompatActivity() {

    private external fun nativeGetSdkVersion(): String
    private external fun nativeGetGpuBadge(): String
    private external fun nativeInspectTab(path: String, tab: Int): String
    private external fun nativeExportCpp(path: String): String
    private external fun nativeProbeVulkanAndPerf(): String
    private external fun nativeExtractBootElf(isoPath: String, outPath: String): String

    private lateinit var heroTitleView: TextView
    private lateinit var heroMetaView: TextView
    private lateinit var modeChipView: TextView
    private lateinit var gpuBadgeView: TextView
    private lateinit var statusTextView: TextView
    private lateinit var statusDotView: TextView
    private lateinit var railTrapsValue: TextView
    private lateinit var railContainer: LinearLayout

    private lateinit var dualPaneContainer: LinearLayout
    private lateinit var singlePaneCard: LinearLayout
    private lateinit var singlePaneTitle: TextView
    private lateinit var singlePaneOutput: TextView
    private lateinit var singlePaneLoadingRow: LinearLayout
    private lateinit var singlePaneLoadingLabel: TextView

    private lateinit var leftPaneTitle: TextView
    private lateinit var leftPaneOutput: TextView
    private lateinit var leftPaneLoadingRow: LinearLayout
    private lateinit var leftPaneLoadingLabel: TextView
    private lateinit var rightPaneTitle: TextView
    private lateinit var rightPaneOutput: TextView
    private lateinit var rightPaneLoadingRow: LinearLayout
    private lateinit var rightPaneLoadingLabel: TextView

    private val tabItems = mutableListOf<TextView>()
    private val tabUnderlines = mutableListOf<View>()
    private val worker = Executors.newSingleThreadExecutor()

    private var openPfd: ParcelFileDescriptor? = null
    private var selectedFilePath: String = ""  // empty => built-in clean-room demo ELF
    private var selectedGameTitle: String = ""
    private var selectedBootElfName: String = "" 
    private var activeTab: Int = 0
    private var lastExportText: String = ""

    // Palette — Matte Obsidian Charcoal + Warm Amber-Gold (zero blue)
    private val colorBgTop = Color.parseColor("#111214")
    private val colorBgMid = Color.parseColor("#16171A")
    private val colorBgBot = Color.parseColor("#0E0F11")
    private val colorSurface = Color.parseColor("#1B1D21")
    private val colorSurfaceAlt = Color.parseColor("#212328")
    private val colorStroke = Color.parseColor("#35383F")
    private val colorStrokeAmber = Color.parseColor("#99F59E0B")
    private val colorAmber = Color.parseColor("#F59E0B")
    private val colorAmberSoft = Color.parseColor("#26F59E0B")
    private val colorAmberDark = Color.parseColor("#D97706")
    private val colorAmberLight = Color.parseColor("#FCD34D")
    private val colorBronze = Color.parseColor("#B45309")
    private val colorReadyGreen = Color.parseColor("#22C55E")
    private val colorTextPrimary = Color.parseColor("#F3F4F6")
    private val colorTextMuted = Color.parseColor("#9CA3AF")
    private val colorTextDim = Color.parseColor("#6B7280")
    private val colorCodeText = Color.parseColor("#E5E7EB")

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = GradientDrawable(
                GradientDrawable.Orientation.TL_BR,
                intArrayOf(colorBgTop, colorBgMid, colorBgBot)
            )
            setPadding(dp(16), dp(12), dp(16), dp(10))
        }

        // ── Top Console Bar ──────────────────────────────────────────────────
        val topBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            background = roundedBox(colorSurface, colorStroke, dp(12))
            setPadding(dp(12), dp(8), dp(12), dp(8))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { bottomMargin = dp(10) }
        }

        // Brand
        val brandRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        brandRow.addView(ImageView(this).apply {
            setImageResource(R.drawable.app_logo)
            scaleType = ImageView.ScaleType.FIT_CENTER
            background = roundedBox(colorBgBot, colorStrokeAmber, dp(8))
            setPadding(dp(2), dp(2), dp(2), dp(2))
            layoutParams = LinearLayout.LayoutParams(dp(34), dp(34)).apply {
                marginEnd = dp(10)
            }
        })
        val brandTextCol = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
        }
        val sdkVer = nativeGetSdkVersion().substringBefore(" ")
        brandTextCol.addView(TextView(this).apply {
            text = "PS2 ELF Recomp SDK"
            setTextColor(colorTextPrimary)
            textSize = 14.5f
            setTypeface(null, Typeface.BOLD)
            maxLines = 1
        })
        brandTextCol.addView(TextView(this).apply {
            text = "v$sdkVer • ARM64 Console Studio"
            setTextColor(colorAmber)
            textSize = 10f
            maxLines = 1
        })
        brandRow.addView(brandTextCol)
        topBar.addView(brandRow)

        topBar.addView(spacer(dp(14)))

        // Center Pill Tabs (TextView avoids AppCompatButton inset/clipping on Android 10 DeX)
        val tabScroll = HorizontalScrollView(this).apply {
            isHorizontalScrollBarEnabled = false
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        val tabRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        val tabNames = listOf("Overview", "Disasm", "C++20", "Traps", "Vulkan")
        tabNames.forEachIndexed { idx, name ->
            val wrapper = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                gravity = Gravity.CENTER_HORIZONTAL
                layoutParams = LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.WRAP_CONTENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT
                )
            }
            val tabView = TextView(this).apply {
                text = name
                setTextColor(colorTextMuted)
                textSize = 12f
                setTypeface(null, Typeface.BOLD)
                gravity = Gravity.CENTER
                maxLines = 1
                isClickable = true
                isFocusable = true
                background = roundedBox(Color.TRANSPARENT, Color.TRANSPARENT, dp(10))
                setPadding(dp(14), dp(7), dp(14), dp(7))
                layoutParams = LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.WRAP_CONTENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT
                )
                setOnClickListener { refreshTab(idx) }
            }
            val underline = View(this).apply {
                layoutParams = LinearLayout.LayoutParams(dp(28), dp(2)).apply {
                    topMargin = dp(2)
                }
                background = roundedBox(Color.TRANSPARENT, Color.TRANSPARENT, dp(2))
            }
            tabItems.add(tabView)
            tabUnderlines.add(underline)
            wrapper.addView(tabView)
            wrapper.addView(underline)
            tabRow.addView(wrapper)
            if (idx < tabNames.lastIndex) tabRow.addView(spacer(dp(6)))
        }
        tabScroll.addView(tabRow)
        topBar.addView(tabScroll)

        // Right Hardware Badge
        gpuBadgeView = TextView(this).apply {
            text = "ARM64 • Vulkan"
            setTextColor(colorAmberLight)
            textSize = 10.5f
            setTypeface(null, Typeface.BOLD)
            maxLines = 1
            background = roundedBox(colorAmberSoft, colorStrokeAmber, dp(12))
            setPadding(dp(10), dp(5), dp(10), dp(5))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { marginStart = dp(10) }
        }
        topBar.addView(gpuBadgeView)
        root.addView(topBar)

        // ── Slim Target Card ─────────────────────────────────────────────────
        val heroCard = LinearLayout(this).apply {
            orientation = if (isWideLayout()) LinearLayout.HORIZONTAL else LinearLayout.VERTICAL
            gravity = if (isWideLayout()) Gravity.CENTER_VERTICAL else Gravity.START
            background = roundedBox(colorSurface, colorStroke, dp(12))
            setPadding(dp(14), dp(11), dp(14), dp(11))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { bottomMargin = dp(10) }
        }

        val heroLeft = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            layoutParams = if (isWideLayout()) {
                LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
            } else {
                LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT
                ).apply { bottomMargin = dp(10) }
            }
        }
        heroLeft.addView(ImageView(this).apply {
            setImageResource(R.drawable.app_logo)
            scaleType = ImageView.ScaleType.FIT_CENTER
            background = roundedBox(colorBgBot, colorStroke, dp(10))
            setPadding(dp(3), dp(3), dp(3), dp(3))
            layoutParams = LinearLayout.LayoutParams(dp(48), dp(48)).apply {
                marginEnd = dp(12)
            }
        })

        val heroInfoCol = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        heroTitleView = TextView(this).apply {
            text = "demo_cleanroom.elf"
            setTextColor(colorTextPrimary)
            textSize = 16.5f
            setTypeface(null, Typeface.BOLD)
            maxLines = 1
        }
        heroMetaView = TextView(this).apply {
            text = "Built-in clean-room ELF32 • Ready for static recompilation"
            setTextColor(colorTextMuted)
            textSize = 11.5f
            maxLines = 1
        }
        val chipsRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(5), 0, 0)
        }
        modeChipView = makeChip("ELF32 READY", colorAmberLight, colorAmberSoft, colorStrokeAmber)
        chipsRow.addView(modeChipView)
        chipsRow.addView(spacer(dp(6)))
        chipsRow.addView(makeChip("R5900", colorTextPrimary, colorSurfaceAlt, colorStroke))
        chipsRow.addView(spacer(dp(6)))
        chipsRow.addView(makeChip("ARM64", colorTextMuted, colorSurfaceAlt, colorStroke))

        heroInfoCol.addView(heroTitleView)
        heroInfoCol.addView(heroMetaView)
        heroInfoCol.addView(chipsRow)
        heroLeft.addView(heroInfoCol)
        heroCard.addView(heroLeft)

        // Hero Action Buttons (TextView-based for crisp consistent rendering)
        val actionScroll = HorizontalScrollView(this).apply {
            isHorizontalScrollBarEnabled = false
        }
        val actionRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        actionRow.addView(makeActionButton("Pick ELF / ISO / BIN", colorSurfaceAlt, colorStroke, colorTextPrimary) { openFilePicker() })
        actionRow.addView(spacer(dp(8)))
        actionRow.addView(makeActionButton("Extract BOOT2", colorSurfaceAlt, colorStroke, colorTextPrimary) { extractBootElfFromSelectedIso() })
        actionRow.addView(spacer(dp(8)))
        actionRow.addView(makeActionButton("Export .cpp", colorAmber, colorAmberDark, Color.parseColor("#111214")) { exportCpp() })
        actionRow.addView(spacer(dp(8)))
        actionRow.addView(makeActionButton("Reset", colorBgBot, colorStroke, colorTextMuted) {
            closeCurrentFd()
            selectedFilePath = ""
            heroTitleView.text = "demo_cleanroom.elf"
            heroMetaView.text = "Built-in clean-room ELF32 • Ready for static recompilation"
            modeChipView.text = "ELF32 READY"
            refreshTab(activeTab)
        })
        actionScroll.addView(actionRow)
        heroCard.addView(actionScroll)
        root.addView(heroCard)

        // ── Main Workspace Row (Hardware Rail + Panes) ───────────────────────
        val workspaceRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
            )
        }

        // Left Hardware Status Rail (visible on wide / DeX screens)
        railContainer = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            visibility = if (isWideLayout()) View.VISIBLE else View.GONE
            layoutParams = LinearLayout.LayoutParams(dp(156), LinearLayout.LayoutParams.MATCH_PARENT).apply {
                marginEnd = dp(10)
            }
        }
        railContainer.addView(makeRailCard("EE MAIN RAM", "32 MB", "Scratchpad 16 KB", colorAmber))
        railContainer.addView(makeRailCard("VU0 / VU1", "Ready", "Vector math + mem", colorReadyGreen))
        railContainer.addView(makeRailCard("GS BUFFER", "640×448", "RGBA32 + Vulkan stage", colorAmberLight))
        val trapsPair = makeRailCardWithValue("TRAPS", "0", "Unsupported ops", colorTextPrimary)
        railTrapsValue = trapsPair.second
        railContainer.addView(trapsPair.first)
        railContainer.addView(makeRailCard("ENGINE", "Static v$sdkVer", "Interpreter fallback", colorAmber))
        workspaceRow.addView(railContainer)

        // Content Stack (Dual-Pane Overview OR Single-Pane Tab)
        val contentHost = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f)
        }

        dualPaneContainer = LinearLayout(this).apply {
            orientation = if (isWideLayout()) LinearLayout.HORIZONTAL else LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
            )
        }

        val leftCard = buildConsolePane("R5900 Disassembly", "LIVE DECODE")
        leftPaneTitle = leftCard.title
        leftPaneOutput = leftCard.output
        leftPaneLoadingRow = leftCard.loadingRow
        leftPaneLoadingLabel = leftCard.loadingLabel

        val rightCard = buildConsolePane("C++20 Static Recomp Output", "RECOMP v$sdkVer")
        rightPaneTitle = rightCard.title
        rightPaneOutput = rightCard.output
        rightPaneLoadingRow = rightCard.loadingRow
        rightPaneLoadingLabel = rightCard.loadingLabel

        dualPaneContainer.addView(leftCard.view, paneParams(first = true))
        dualPaneContainer.addView(rightCard.view, paneParams(first = false))
        contentHost.addView(dualPaneContainer)

        val single = buildConsolePane("Console Output", "v$sdkVer")
        singlePaneCard = single.view
        singlePaneTitle = single.title
        singlePaneOutput = single.output
        singlePaneLoadingRow = single.loadingRow
        singlePaneLoadingLabel = single.loadingLabel
        singlePaneCard.layoutParams = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
        )
        singlePaneCard.visibility = View.GONE
        contentHost.addView(singlePaneCard)

        workspaceRow.addView(contentHost)
        root.addView(workspaceRow)

        // ── Bottom Status Bar ────────────────────────────────────────────────
        val footer = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(4), dp(8), dp(4), 0)
        }
        statusDotView = TextView(this).apply {
            text = "● READY"
            setTextColor(colorAmber)
            textSize = 10.5f
            setTypeface(null, Typeface.BOLD)
            setPadding(0, 0, dp(10), 0)
        }
        statusTextView = TextView(this).apply {
            text = "Target: arm64-v8a  •  Zero-Copy ISO9660 Streaming  •  Full Untruncated C++20 Export  •  v$sdkVer"
            setTextColor(colorTextDim)
            textSize = 10.5f
            maxLines = 1
        }
        footer.addView(statusDotView)
        footer.addView(statusTextView)
        root.addView(footer)

        setContentView(root)
        loadGpuBadgeAsync()
        refreshTab(0)
    }

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        railContainer.visibility = if (isWideLayout()) View.VISIBLE else View.GONE
        dualPaneContainer.orientation = if (isWideLayout()) LinearLayout.HORIZONTAL else LinearLayout.VERTICAL
        if (dualPaneContainer.childCount == 2) {
            dualPaneContainer.getChildAt(0).layoutParams = paneParams(first = true)
            dualPaneContainer.getChildAt(1).layoutParams = paneParams(first = false)
        }
    }

    override fun onDestroy() {
        closeCurrentFd()
        worker.shutdownNow()
        super.onDestroy()
    }

    private fun isWideLayout(): Boolean = resources.configuration.screenWidthDp >= 700

    private fun paneParams(first: Boolean): LinearLayout.LayoutParams = if (isWideLayout()) {
        LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f).apply {
            if (first) marginEnd = dp(5) else marginStart = dp(5)
        }
    } else {
        LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f).apply {
            if (first) bottomMargin = dp(8)
        }
    }

    private data class ConsolePane(
        val view: LinearLayout,
        val title: TextView,
        val output: TextView,
        val loadingRow: LinearLayout,
        val loadingLabel: TextView
    )

    private fun buildConsolePane(initialTitle: String, badge: String): ConsolePane {
        val card = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = roundedBox(colorSurface, colorStroke, dp(12))
            setPadding(dp(12), dp(10), dp(12), dp(10))
        }
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, 0, 0, dp(8))
        }
        val titleView = TextView(this).apply {
            text = initialTitle
            setTextColor(colorTextPrimary)
            textSize = 13f
            setTypeface(null, Typeface.BOLD)
            maxLines = 1
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        header.addView(titleView)
        header.addView(makeChip(badge, colorAmberLight, colorAmberSoft, colorStrokeAmber))
        card.addView(header)

        val divider = View(this).apply {
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(1)
            ).apply { bottomMargin = dp(8) }
            setBackgroundColor(colorStroke)
        }
        card.addView(divider)

        val loadingRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            background = roundedBox(colorSurfaceAlt, colorStrokeAmber, dp(10))
            setPadding(dp(14), dp(12), dp(14), dp(12))
            visibility = View.GONE
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { bottomMargin = dp(8) }
        }
        val spinner = ProgressBar(this, null, android.R.attr.progressBarStyleSmall).apply {
            isIndeterminate = true
            indeterminateTintList = ColorStateList.valueOf(colorAmber)
            layoutParams = LinearLayout.LayoutParams(dp(22), dp(22)).apply { marginEnd = dp(12) }
        }
        val loadingLabel = TextView(this).apply {
            text = "Processing..."
            setTextColor(colorAmberLight)
            textSize = 12f
            setTypeface(null, Typeface.BOLD)
        }
        loadingRow.addView(spinner)
        loadingRow.addView(loadingLabel)
        card.addView(loadingRow)

        val scroll = ScrollView(this).apply {
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
            )
        }
        val outputView = TextView(this).apply {
            setTextColor(colorCodeText)
            textSize = 11.2f
            typeface = Typeface.MONOSPACE
            setLineSpacing(dp(2).toFloat(), 1f)
            setTextIsSelectable(true)
        }
        scroll.addView(outputView)
        card.addView(scroll)
        return ConsolePane(card, titleView, outputView, loadingRow, loadingLabel)
    }

    private fun makeRailCard(label: String, value: String, sub: String, valueColor: Int): LinearLayout =
        makeRailCardWithValue(label, value, sub, valueColor).first

    private fun makeRailCardWithValue(
        label: String,
        value: String,
        sub: String,
        valueColor: Int
    ): Pair<LinearLayout, TextView> {
        val card = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = roundedBox(colorSurface, colorStroke, dp(10))
            setPadding(dp(11), dp(9), dp(11), dp(9))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { bottomMargin = dp(8) }
        }
        card.addView(TextView(this).apply {
            text = label
            setTextColor(colorTextDim)
            textSize = 9.5f
            setTypeface(null, Typeface.BOLD)
            maxLines = 1
        })
        val valView = TextView(this).apply {
            text = value
            setTextColor(valueColor)
            textSize = 14f
            setTypeface(null, Typeface.BOLD)
            setPadding(0, dp(2), 0, dp(1))
            maxLines = 1
        }
        card.addView(valView)
        card.addView(TextView(this).apply {
            text = sub
            setTextColor(colorTextMuted)
            textSize = 9.8f
            maxLines = 1
        })
        return card to valView
    }

    private fun makeChip(label: String, textColor: Int, bg: Int, stroke: Int): TextView = TextView(this).apply {
        text = label
        setTextColor(textColor)
        textSize = 9.8f
        setTypeface(null, Typeface.BOLD)
        maxLines = 1
        background = roundedBox(bg, stroke, dp(8))
        setPadding(dp(7), dp(3), dp(7), dp(3))
    }

    private fun makeActionButton(
        label: String,
        bg: Int,
        stroke: Int,
        textColor: Int,
        onClick: () -> Unit
    ): TextView = TextView(this).apply {
        text = label
        setTextColor(textColor)
        textSize = 11.8f
        setTypeface(null, Typeface.BOLD)
        gravity = Gravity.CENTER
        maxLines = 1
        isClickable = true
        isFocusable = true
        background = roundedBox(bg, stroke, dp(10))
        setPadding(dp(13), dp(8), dp(13), dp(8))
        setOnClickListener { onClick() }
    }

    private fun highlightDisasm(src: String): CharSequence {
        val sb = SpannableStringBuilder(src)
        val lines = src.split('\n')
        var offset = 0
        for (line in lines) {
            val len = line.length
            when {
                line.startsWith("===") -> sb.setSpan(ForegroundColorSpan(colorAmber), offset, offset + len, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                line.startsWith(";") -> sb.setSpan(ForegroundColorSpan(colorTextDim), offset, offset + len, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                line.startsWith("0x") && len > 20 -> {
                    val endAddr = line.indexOf(' ').takeIf { it > 0 } ?: 10
                    sb.setSpan(ForegroundColorSpan(colorTextMuted), offset, offset + endAddr, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                    val mStart = offset + 20
                    if (mStart < offset + len) {
                        val mEnd = line.indexOf(' ', 20).takeIf { it > 20 } ?: len
                        sb.setSpan(ForegroundColorSpan(colorAmberLight), mStart, offset + mEnd, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                    }
                }
            }
            offset += len + 1
        }
        return sb
    }

    private fun highlightCpp(src: String): CharSequence {
        val sb = SpannableStringBuilder(src)
        val lines = src.split('\n')
        var offset = 0
        for (line in lines) {
            val trim = line.trimStart()
            val len = line.length
            when {
                trim.startsWith("//") || trim.startsWith("/*") ->
                    sb.setSpan(ForegroundColorSpan(colorTextDim), offset, offset + len, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                trim.startsWith("#include") ->
                    sb.setSpan(ForegroundColorSpan(colorAmber), offset, offset + len, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                trim.startsWith("void ") || trim.startsWith("namespace ") || trim.startsWith("return") ->
                    sb.setSpan(ForegroundColorSpan(colorAmberLight), offset, offset + len, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
            }
            offset += len + 1
        }
        return sb
    }

    private fun updateTrapsFromReport(report: String) {
        val m = Regex("Unsupported:\\s*(\\d+)").find(report)
        if (m != null) {
            val count = m.groupValues[1]
            railTrapsValue.text = count
            val clean = count.toLongOrNull() == 0L
            railTrapsValue.setTextColor(if (clean) colorReadyGreen else colorAmber)
            // A successful analysis/export is not the same as a fully translated game.
            statusDotView.text = if (clean) "● READY · 0 UNSUPPORTED" else "● REVIEW REQUIRED · $count UNSUPPORTED"
            statusDotView.setTextColor(if (clean) colorReadyGreen else colorAmberLight)
        }
    }

    private fun loadGpuBadgeAsync() {
        worker.execute {
            val badge = nativeGetGpuBadge()
            runOnUiThread { gpuBadgeView.text = badge }
        }
    }

    private fun closeCurrentFd() {
        try { openPfd?.close() } catch (_: Exception) {}
        openPfd = null
    }

    private fun refreshTab(tab: Int) {
        activeTab = tab
        tabItems.forEachIndexed { i, tv ->
            val selected = (i == tab)
            tv.setTextColor(if (selected) colorAmberLight else colorTextMuted)
            tv.background = roundedBox(
                if (selected) colorAmberSoft else Color.TRANSPARENT,
                if (selected) colorStrokeAmber else Color.TRANSPARENT,
                dp(10)
            )
            tabUnderlines[i].background = roundedBox(
                if (selected) colorAmber else Color.TRANSPARENT,
                Color.TRANSPARENT,
                dp(2)
            )
        }

        val path = selectedFilePath
        if (tab == 0) {
            dualPaneContainer.visibility = View.VISIBLE
            singlePaneCard.visibility = View.GONE
            statusDotView.text = "● BUSY"
            leftPaneLoadingLabel.text = "Decoding R5900 instructions..."
            leftPaneLoadingRow.visibility = View.VISIBLE
            leftPaneOutput.text = ""
            rightPaneLoadingLabel.text = "Generating C++20 static recomp..."
            rightPaneLoadingRow.visibility = View.VISIBLE
            rightPaneOutput.text = ""
            worker.execute {
                val summary = nativeInspectTab(path, 0)
                val disasmOrSummary = if (summary.startsWith("=== ISO9660")) summary else nativeInspectTab(path, 1)
                val cppOrSummary = if (summary.startsWith("=== ISO9660")) summary else nativeInspectTab(path, 2)
                val trapsReport = if (summary.startsWith("=== ISO9660")) "" else nativeInspectTab(path, 3)
                runOnUiThread {
                    statusDotView.text = "● READY"
                    leftPaneLoadingRow.visibility = View.GONE
                    rightPaneLoadingRow.visibility = View.GONE
                    if (summary.startsWith("=== ISO9660")) {
                        leftPaneTitle.text = "ISO9660 Disc Summary"
                        rightPaneTitle.text = "Next Step"
                        leftPaneOutput.text = summary
                        rightPaneOutput.text = "Tap \"Extract BOOT2\" above to stream and statically recompile the main PS2 executable."
                    } else {
                        leftPaneTitle.text = "R5900 Disassembly"
                        rightPaneTitle.text = "C++20 Static Recomp Output"
                        leftPaneOutput.text = highlightDisasm(disasmOrSummary)
                        rightPaneOutput.text = highlightCpp(cppOrSummary)
                        updateTrapsFromReport(trapsReport)
                    }
                }
            }
            return
        }

        dualPaneContainer.visibility = View.GONE
        singlePaneCard.visibility = View.VISIBLE
        val title = when (tab) {
            1 -> "R5900 Disassembly"
            2 -> "C++20 Code (24 KB Preview — tap Export .cpp for full file)"
            3 -> "Unsupported R5900 Instructions · Review Before Porting"
            else -> "Vulkan Capabilities & Profiler Telemetry"
        }
        singlePaneTitle.text = title
        singlePaneLoadingLabel.text = when (tab) {
            1 -> "Disassembling R5900 code..."
            2 -> "Generating C++20 preview..."
            3 -> "Analyzing R5900 traps & heuristics..."
            else -> "Probing Vulkan GPU capabilities..."
        }
        singlePaneLoadingRow.visibility = View.VISIBLE
        singlePaneOutput.text = ""
        worker.execute {
            val text = if (tab == 4) {
                nativeProbeVulkanAndPerf()
            } else {
                nativeInspectTab(path, tab)
            }
            runOnUiThread {
                singlePaneLoadingRow.visibility = View.GONE
                singlePaneOutput.text = when (tab) {
                    1 -> highlightDisasm(text)
                    2 -> highlightCpp(text)
                    else -> text
                }
                if (tab == 3) updateTrapsFromReport(text)
            }
        }
    }

    private fun extractBootElfFromSelectedIso() {
        val isoPath = selectedFilePath
        if (isoPath.isEmpty()) {
            showSingleMessage("Notice", "Pick an .iso or raw .bin disc image first using \"Pick ELF / ISO / BIN\".")
            return
        }
        showSingleLoading("Extracting BOOT2 ELF", "Streaming BOOT2 ELF from ISO/BIN disc image...")
        val outFile = File(cacheDir, "extracted_boot2.elf")
        worker.execute {
            val rawResult = nativeExtractBootElf(isoPath, outFile.absolutePath)
            runOnUiThread {
                singlePaneLoadingRow.visibility = View.GONE
                val parts = rawResult.split("|", limit = 2)
                val outPathResult = parts[0]
                val bootName = if (parts.size > 1 && parts[1].isNotBlank()) parts[1].trim() else "BOOT2.ELF"
                if (outPathResult == outFile.absolutePath && outFile.exists()) {
                    closeCurrentFd()
                    selectedFilePath = outFile.absolutePath
                    selectedBootElfName = bootName
                    val title = if (selectedGameTitle.isNotBlank()) selectedGameTitle else bootName
                    heroTitleView.text = title
                    heroMetaView.text = "${formatSize(outFile.length())} • $bootName • ISO/BIN Disc"
                    modeChipView.text = "ELF32 READY"
                    refreshTab(0)
                } else {
                    showSingleMessage("Extract Error", rawResult)
                }
            }
        }
    }

    private fun exportCpp() {
        val path = selectedFilePath
        showSingleLoading("C++20 Export", "Generating full untruncated C++20 export...")
        worker.execute {
            val generated = nativeExportCpp(path)
            if (generated.startsWith("Error:")) {
                runOnUiThread { showSingleMessage("Export Error", generated) }
                return@execute
            }
            lastExportText = generated
            runOnUiThread {
                val intent = Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
                    addCategory(Intent.CATEGORY_OPENABLE)
                    type = "text/plain"
                    putExtra(Intent.EXTRA_TITLE, "recompiled_ps2.cpp")
                }
                @Suppress("DEPRECATION")
                startActivityForResult(intent, REQ_SAVE_CPP)
            }
        }
    }

    private fun showSingleMessage(title: String, message: String) {
        dualPaneContainer.visibility = View.GONE
        singlePaneCard.visibility = View.VISIBLE
        singlePaneLoadingRow.visibility = View.GONE
        singlePaneTitle.text = title
        singlePaneOutput.text = message
    }

    private fun showSingleLoading(title: String, status: String) {
        dualPaneContainer.visibility = View.GONE
        singlePaneCard.visibility = View.VISIBLE
        singlePaneTitle.text = title
        singlePaneLoadingLabel.text = status
        singlePaneLoadingRow.visibility = View.VISIBLE
        singlePaneOutput.text = ""
    }

    private fun openFilePicker() {
        val intent = Intent(Intent.ACTION_OPEN_DOCUMENT).apply {
            addCategory(Intent.CATEGORY_OPENABLE)
            type = "*/*"
        }
        @Suppress("DEPRECATION")
        startActivityForResult(intent, REQ_PICK_FILE)
    }

    @Deprecated("Deprecated in Java")
    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        @Suppress("DEPRECATION")
        super.onActivityResult(requestCode, resultCode, data)
        if (resultCode != Activity.RESULT_OK) return
        val uri = data?.data ?: return
        if (requestCode == REQ_PICK_FILE) {
            showSingleMessage("Opening File", "Opening file via zero-copy descriptor...")
            worker.execute {
                val displayName = queryDisplayName(uri)
                val sizeBytes = queryFileSize(uri)
                try {
                    val pfd = contentResolver.openFileDescriptor(uri, "r")
                    if (pfd != null) {
                        closeCurrentFd()
                        openPfd = pfd
                        selectedFilePath = "/proc/self/fd/${pfd.fd}"
                        val cleanGameTitle = displayName.replace(Regex("\\.(iso|bin|elf)$", RegexOption.IGNORE_CASE), "").trim()
                        selectedGameTitle = if (cleanGameTitle.isNotEmpty()) cleanGameTitle else displayName
                        selectedBootElfName = if (displayName.endsWith(".elf", ignoreCase = true)) displayName else ""
                        runOnUiThread {
                            heroTitleView.text = selectedGameTitle
                            val metaSuffix = if (selectedBootElfName.isNotEmpty()) "$selectedBootElfName • ELF32" else "ISO/BIN Disc"
                            heroMetaView.text = "${formatSize(sizeBytes)} • $metaSuffix"
                            modeChipView.text = "ZERO-COPY"
                            refreshTab(0)
                        }
                    } else {
                        runOnUiThread { showSingleMessage("Open Error", "Error: Unable to open file descriptor.") }
                    }
                } catch (e: Exception) {
                    runOnUiThread { showSingleMessage("Open Error", "Error opening file: ${e.message}") }
                }
            }
        } else if (requestCode == REQ_SAVE_CPP) {
            val content = lastExportText
            worker.execute {
                try {
                    val bytes = content.toByteArray(Charsets.UTF_8)
                    contentResolver.openOutputStream(uri)?.use { out ->
                        out.write(bytes)
                    }
                    val lineCount = content.count { it == '\n' } + 1
                    val previewLimit = 8000
                    val preview = if (content.length > previewLimit) {
                        content.substring(0, previewLimit) + "\n// ... (full file saved to disk)"
                    } else {
                        content
                    }
                    runOnUiThread {
                        showSingleMessage(
                            "Export Complete",
                            "Exported full C++20 file: ${formatSize(bytes.size.toLong())} ($lineCount lines)\n\n$preview"
                        )
                    }
                } catch (e: Exception) {
                    runOnUiThread { showSingleMessage("Export Error", "Error exporting file: ${e.message}") }
                }
            }
        }
    }

    private fun queryDisplayName(uri: Uri): String {
        var name = "selected.bin"
        contentResolver.query(uri, null, null, null, null)?.use { c ->
            val idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME)
            if (idx >= 0 && c.moveToFirst()) name = c.getString(idx) ?: name
        }
        return name
    }

    private fun queryFileSize(uri: Uri): Long {
        var size = -1L
        contentResolver.query(uri, null, null, null, null)?.use { c ->
            val idx = c.getColumnIndex(OpenableColumns.SIZE)
            if (idx >= 0 && c.moveToFirst() && !c.isNull(idx)) size = c.getLong(idx)
        }
        return size
    }

    private fun formatSize(bytes: Long): String = when {
        bytes < 0 -> "unknown size"
        bytes >= 1024L * 1024L * 1024L -> "%.2f GB".format(bytes / (1024.0 * 1024.0 * 1024.0))
        bytes >= 1024L * 1024L -> "%.2f MB".format(bytes / (1024.0 * 1024.0))
        else -> "$bytes B"
    }

    private fun roundedBox(fill: Int, stroke: Int, radiusPx: Int): GradientDrawable =
        GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = radiusPx.toFloat()
            setColor(fill)
            if (stroke != Color.TRANSPARENT) setStroke(dp(1), stroke)
        }

    private fun spacer(widthPx: Int): View = View(this).apply {
        layoutParams = LinearLayout.LayoutParams(widthPx, 1)
    }

    private fun dp(v: Int): Int = (v * resources.displayMetrics.density).toInt()

    companion object {
        private const val REQ_PICK_FILE = 1001
        private const val REQ_SAVE_CPP = 1002
        init { System.loadLibrary("ps2sdk_native") }
    }
}
