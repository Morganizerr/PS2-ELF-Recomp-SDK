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
 * PS2 ELF Recomp SDK — Windows Dark Monochrome IDE UI (v0.7.0).
 * Neutral matte-charcoal desktop chrome inspired by Visual Studio / Windows 11 Dark.
 * Zero colored UI accents on chrome (buttons, tabs, borders, sidebar, status bar);
 * color is reserved exclusively for syntax highlighting inside code panes.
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
    private lateinit var paneSplitter: View
    private lateinit var singlePaneCard: LinearLayout
    private lateinit var singlePaneTitle: TextView
    private lateinit var singlePaneBadge: TextView
    private lateinit var singlePaneOutput: TextView
    private lateinit var singlePaneLoadingRow: LinearLayout
    private lateinit var singlePaneLoadingLabel: TextView

    private lateinit var leftPaneTitle: TextView
    private lateinit var leftPaneBadge: TextView
    private lateinit var leftPaneOutput: TextView
    private lateinit var leftPaneLoadingRow: LinearLayout
    private lateinit var leftPaneLoadingLabel: TextView
    private lateinit var rightPaneTitle: TextView
    private lateinit var rightPaneBadge: TextView
    private lateinit var rightPaneOutput: TextView
    private lateinit var rightPaneLoadingRow: LinearLayout
    private lateinit var rightPaneLoadingLabel: TextView

    private val tabContainers = mutableListOf<LinearLayout>()
    private val tabItems = mutableListOf<TextView>()
    private val tabTopBars = mutableListOf<View>()
    private val worker = Executors.newSingleThreadExecutor()

    private var openPfd: ParcelFileDescriptor? = null
    private var selectedFilePath: String = ""  // empty => built-in clean-room demo ELF
    private var selectedGameTitle: String = ""
    private var selectedBootElfName: String = ""
    private var activeTab: Int = 0
    private var lastExportText: String = ""
    private var lastTranslatedCount: String = ""
    private var lastTrapCount: String = "0"
    private var sdkVer: String = "0.7.0"

    // ── Monochrome IDE Chrome Palette (zero color accents on chrome) ──────────
    private val colorBgEditor = Color.parseColor("#181818")
    private val colorBgPanel = Color.parseColor("#1F1F1F")
    private val colorBgControl = Color.parseColor("#252525")
    private val colorBgStatus = Color.parseColor("#141414")
    private val colorBorder = Color.parseColor("#2D2D2D")
    private val colorBorderStrong = Color.parseColor("#3D3D3D")
    private val colorBtnPrimaryBg = Color.parseColor("#DCDCDC")
    private val colorBtnPrimaryText = Color.parseColor("#181818")
    private val colorTabIndicator = Color.parseColor("#D4D4D4")
    private val colorTextPrimary = Color.parseColor("#E6E6E6")
    private val colorTextSecondary = Color.parseColor("#9E9E9E")
    private val colorTextDim = Color.parseColor("#6E6E6E")
    private val colorCodeDefault = Color.parseColor("#D4D4D4")

    // ── Syntax Highlighting Palette (ONLY for code panes) ─────────────────────
    private val synComment = Color.parseColor("#6A9955")
    private val synKeyword = Color.parseColor("#C586C0")
    private val synMnemonic = Color.parseColor("#569CD6")
    private val synType = Color.parseColor("#4EC9B0")
    private val synFunction = Color.parseColor("#DCDCAA")
    private val synString = Color.parseColor("#CE9178")
    private val synNumber = Color.parseColor("#B5CEA8")
    private val synAddress = Color.parseColor("#8E8E8E")

    private val regRegex = Regex("\\$[a-z0-9]+")
    private val hexNumRegex = Regex("(?<![A-Za-z_])(?:-?0x[0-9a-fA-F]+|-?\\d+)(?![A-Za-z0-9_])")
    private val strRegex = Regex("\"[^\"]*\"")
    private val cppKeywordRegex = Regex("\\b(?:namespace|void|if|else|return|for|while|switch|case|break|continue|const|constexpr|static|auto|struct|class|using|typename|true|false|nullptr)\\b")
    private val cppTypeRegex = Regex("\\b(?:EeRuntime|uint8_t|uint16_t|uint32_t|uint64_t|int8_t|int16_t|int32_t|int64_t|size_t|float|double|bool|char|int)\\b")
    private val cppFuncRegex = Regex("\\b(?:region_[0-9a-fA-F]+|sub_[0-9a-fA-F]+)\\b")

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        sdkVer = nativeGetSdkVersion().substringBefore(" ")

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(colorBgEditor)
        }

        // ── 1. Title Bar ─────────────────────────────────────────────────────
        val titleBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundColor(colorBgEditor)
            setPadding(dp(10), dp(6), dp(10), dp(6))
        }
        titleBar.addView(ImageView(this).apply {
            setImageResource(R.drawable.app_logo)
            scaleType = ImageView.ScaleType.FIT_CENTER
            colorFilter = android.graphics.PorterDuffColorFilter(
                Color.parseColor("#CCCCCC"),
                android.graphics.PorterDuff.Mode.SRC_ATOP
            )
            alpha = 0.9f
            layoutParams = LinearLayout.LayoutParams(dp(18), dp(18)).apply {
                marginEnd = dp(8)
            }
        })
        titleBar.addView(TextView(this).apply {
            text = "PS2 ELF Recomp SDK"
            setTextColor(colorTextPrimary)
            textSize = 12.5f
            setTypeface(null, Typeface.BOLD)
            maxLines = 1
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        })
        gpuBadgeView = TextView(this).apply {
            text = "ARM64 • Vulkan"
            setTextColor(colorTextSecondary)
            textSize = 10f
            maxLines = 1
            background = flatBox(colorBgPanel, colorBorder, dp(2))
            setPadding(dp(8), dp(3), dp(8), dp(3))
        }
        titleBar.addView(gpuBadgeView)
        root.addView(titleBar)

        // ── 2. Desktop Menu Strip ────────────────────────────────────────────
        val menuStrip = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundColor(colorBgEditor)
            setPadding(dp(10), dp(2), dp(10), dp(5))
        }
        val menuItems = listOf(
            "File" to { openFilePicker() },
            "Build" to { extractBootElfFromSelectedIso() },
            "Tools" to { refreshTab(3) },
            "Vulkan" to { refreshTab(4) },
            "Help" to { refreshTab(0) }
        )
        menuItems.forEach { (label, action) ->
            menuStrip.addView(TextView(this).apply {
                text = label
                setTextColor(colorTextSecondary)
                textSize = 11f
                isClickable = true
                isFocusable = true
                setPadding(dp(7), dp(3), dp(7), dp(3))
                setOnClickListener { action() }
            })
        }
        root.addView(menuStrip)
        root.addView(hDivider())

        // ── 3. Slim Flat Toolbar ─────────────────────────────────────────────
        val toolbar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundColor(colorBgPanel)
            setPadding(dp(10), dp(7), dp(10), dp(7))
        }
        val actionScroll = HorizontalScrollView(this).apply {
            isHorizontalScrollBarEnabled = false
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        val actionRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        actionRow.addView(makeToolbarButton("Open ISO/ELF", colorBgControl, colorBorderStrong, colorTextPrimary) { openFilePicker() })
        actionRow.addView(spacer(dp(6)))
        actionRow.addView(makeToolbarButton("Extract BOOT2", colorBgControl, colorBorderStrong, colorTextPrimary) { extractBootElfFromSelectedIso() })
        actionRow.addView(spacer(dp(6)))
        actionRow.addView(makeToolbarButton("Export .cpp", colorBtnPrimaryBg, colorTextPrimary, colorBtnPrimaryText) { exportCpp() })
        actionRow.addView(spacer(dp(6)))
        actionRow.addView(makeToolbarButton("Reset", colorBgControl, colorBorderStrong, colorTextSecondary) {
            closeCurrentFd()
            selectedFilePath = ""
            selectedGameTitle = ""
            selectedBootElfName = ""
            lastTranslatedCount = ""
            lastTrapCount = "0"
            heroTitleView.text = "demo_cleanroom.elf"
            heroMetaView.text = "Built-in clean-room ELF32"
            modeChipView.text = "ELF32 • R5900"
            railTrapsValue.text = "0"
            refreshTab(activeTab)
        })
        actionScroll.addView(actionRow)
        toolbar.addView(actionScroll)

        if (isWideLayout()) {
            toolbar.addView(TextView(this).apply {
                text = "v$sdkVer • ARM64"
                setTextColor(colorTextDim)
                textSize = 10.5f
                typeface = Typeface.MONOSPACE
                background = flatBox(colorBgEditor, colorBorder, dp(2))
                setPadding(dp(10), dp(5), dp(10), dp(5))
                layoutParams = LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.WRAP_CONTENT,
                    LinearLayout.LayoutParams.WRAP_CONTENT
                ).apply { marginStart = dp(8) }
            })
        }
        root.addView(toolbar)
        root.addView(hDivider())

        // ── 4. Main Workspace (Explorer Sidebar + Editor Area) ───────────────
        val workspaceRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
            )
        }

        // Left Explorer Sidebar (visible on wide / DeX screens)
        railContainer = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(colorBgPanel)
            visibility = if (isWideLayout()) View.VISIBLE else View.GONE
            layoutParams = LinearLayout.LayoutParams(dp(192), LinearLayout.LayoutParams.MATCH_PARENT)
        }
        val railScroll = ScrollView(this).apply {
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.MATCH_PARENT
            )
        }
        val railInner = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(12), dp(10), dp(12), dp(10))
        }

        // PROJECT section
        railInner.addView(makeSectionHeader("▾ PROJECT"))
        heroTitleView = TextView(this).apply {
            text = "demo_cleanroom.elf"
            setTextColor(colorTextPrimary)
            textSize = 11.5f
            setTypeface(null, Typeface.BOLD)
            maxLines = 2
            setPadding(0, dp(4), 0, dp(2))
        }
        heroMetaView = TextView(this).apply {
            text = "Built-in clean-room ELF32"
            setTextColor(colorTextSecondary)
            textSize = 10.2f
            maxLines = 2
        }
        modeChipView = TextView(this).apply {
            text = "ELF32 • R5900"
            setTextColor(colorTextDim)
            textSize = 9.8f
            typeface = Typeface.MONOSPACE
            setPadding(0, dp(2), 0, dp(10))
        }
        railInner.addView(heroTitleView)
        railInner.addView(heroMetaView)
        railInner.addView(modeChipView)
        railInner.addView(hDivider())

        // RUNTIME section
        val runtimeHeader = makeSectionHeader("▾ RUNTIME").apply {
            setPadding(0, dp(10), 0, dp(4))
        }
        railInner.addView(runtimeHeader)
        railInner.addView(makeKvRow("EE RAM", "32 MB").first)
        railInner.addView(makeKvRow("VU0/VU1", "Ready").first)
        railInner.addView(makeKvRow("GS Mode", "640×448").first)
        val trapsPair = makeKvRow("Traps", "0")
        railTrapsValue = trapsPair.second
        railInner.addView(trapsPair.first)
        railInner.addView(makeKvRow("Target", "arm64-v8a").first)

        val spacerAfterRuntime = View(this).apply {
            layoutParams = LinearLayout.LayoutParams(1, dp(10))
        }
        railInner.addView(spacerAfterRuntime)
        railInner.addView(hDivider())

        // ENGINE section
        val engineHeader = makeSectionHeader("▾ ENGINE").apply {
            setPadding(0, dp(10), 0, dp(4))
        }
        railInner.addView(engineHeader)
        railInner.addView(TextView(this).apply {
            text = "Static Recomp v$sdkVer"
            setTextColor(colorTextSecondary)
            textSize = 10.2f
            typeface = Typeface.MONOSPACE
            setPadding(0, dp(2), 0, dp(2))
        })
        railInner.addView(TextView(this).apply {
            text = "Zero-copy ISO9660"
            setTextColor(colorTextDim)
            textSize = 10f
            setPadding(0, dp(1), 0, dp(2))
        })
        railInner.addView(TextView(this).apply {
            text = "No silent NOP traps"
            setTextColor(colorTextDim)
            textSize = 10f
            setPadding(0, dp(1), 0, dp(2))
        })

        railScroll.addView(railInner)
        railContainer.addView(railScroll)
        workspaceRow.addView(railContainer)
        workspaceRow.addView(vDivider())

        // Right Editor Area
        val editorColumn = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(colorBgEditor)
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f)
        }

        // Flat Desktop Editor Tab Strip
        val tabBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setBackgroundColor(colorBgPanel)
        }
        val tabScroll = HorizontalScrollView(this).apply {
            isHorizontalScrollBarEnabled = false
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            )
        }
        val tabRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.BOTTOM
        }
        val tabNames = listOf("Overview", "Disasm", "C++20", "Traps", "Vulkan")
        tabNames.forEachIndexed { idx, name ->
            val container = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                isClickable = true
                isFocusable = true
                setOnClickListener { refreshTab(idx) }
            }
            val topBar = View(this).apply {
                layoutParams = LinearLayout.LayoutParams(
                    LinearLayout.LayoutParams.MATCH_PARENT, dp(2)
                )
                setBackgroundColor(Color.TRANSPARENT)
            }
            val tabView = TextView(this).apply {
                text = name
                setTextColor(colorTextSecondary)
                textSize = 11.5f
                gravity = Gravity.CENTER
                maxLines = 1
                setPadding(dp(16), dp(7), dp(16), dp(7))
            }
            container.addView(topBar)
            container.addView(tabView)
            tabContainers.add(container)
            tabTopBars.add(topBar)
            tabItems.add(tabView)
            tabRow.addView(container)
            tabRow.addView(vDivider())
        }
        tabScroll.addView(tabRow)
        tabBar.addView(tabScroll)
        editorColumn.addView(tabBar)
        editorColumn.addView(hDivider())

        // Dual-Pane Overview OR Single-Pane Tab
        dualPaneContainer = LinearLayout(this).apply {
            orientation = if (isWideLayout()) LinearLayout.HORIZONTAL else LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
            )
        }

        val leftCard = buildEditorPane("R5900 Disassembly", "LIVE DECODE")
        leftPaneTitle = leftCard.title
        leftPaneBadge = leftCard.badge
        leftPaneOutput = leftCard.output
        leftPaneLoadingRow = leftCard.loadingRow
        leftPaneLoadingLabel = leftCard.loadingLabel

        paneSplitter = View(this).apply {
            setBackgroundColor(colorBorder)
            layoutParams = splitterParams()
        }

        val rightCard = buildEditorPane("C++20 Static Recomp Output", "ps2_recomp_out.cpp")
        rightPaneTitle = rightCard.title
        rightPaneBadge = rightCard.badge
        rightPaneOutput = rightCard.output
        rightPaneLoadingRow = rightCard.loadingRow
        rightPaneLoadingLabel = rightCard.loadingLabel

        dualPaneContainer.addView(leftCard.view, paneParams())
        dualPaneContainer.addView(paneSplitter)
        dualPaneContainer.addView(rightCard.view, paneParams())
        editorColumn.addView(dualPaneContainer)

        val single = buildEditorPane("Console Output", "v$sdkVer")
        singlePaneCard = single.view
        singlePaneTitle = single.title
        singlePaneBadge = single.badge
        singlePaneOutput = single.output
        singlePaneLoadingRow = single.loadingRow
        singlePaneLoadingLabel = single.loadingLabel
        singlePaneCard.layoutParams = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
        )
        singlePaneCard.visibility = View.GONE
        editorColumn.addView(singlePaneCard)

        workspaceRow.addView(editorColumn)
        root.addView(workspaceRow)

        // ── 5. Bottom Monochrome Status Bar ──────────────────────────────────
        root.addView(hDivider())
        val footer = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundColor(colorBgStatus)
            setPadding(dp(12), dp(4), dp(12), dp(4))
        }
        statusDotView = TextView(this).apply {
            text = "Ready"
            setTextColor(colorTextPrimary)
            textSize = 10f
            maxLines = 1
        }
        statusTextView = TextView(this).apply {
            text = "  |  arm64-v8a  |  0 traps  |  v$sdkVer"
            setTextColor(colorTextSecondary)
            textSize = 10f
            maxLines = 1
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        footer.addView(statusDotView)
        footer.addView(statusTextView)
        if (isWideLayout()) {
            footer.addView(TextView(this).apply {
                text = "UTF-8  |  LF  |  C++20"
                setTextColor(colorTextDim)
                textSize = 10f
                maxLines = 1
            })
        }
        root.addView(footer)

        setContentView(root)
        loadGpuBadgeAsync()
        refreshTab(0)
    }

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        railContainer.visibility = if (isWideLayout()) View.VISIBLE else View.GONE
        dualPaneContainer.orientation = if (isWideLayout()) LinearLayout.HORIZONTAL else LinearLayout.VERTICAL
        paneSplitter.layoutParams = splitterParams()
        if (dualPaneContainer.childCount == 3) {
            dualPaneContainer.getChildAt(0).layoutParams = paneParams()
            dualPaneContainer.getChildAt(2).layoutParams = paneParams()
        }
    }

    override fun onDestroy() {
        closeCurrentFd()
        worker.shutdownNow()
        super.onDestroy()
    }

    private fun isWideLayout(): Boolean = resources.configuration.screenWidthDp >= 700

    private fun paneParams(): LinearLayout.LayoutParams = if (isWideLayout()) {
        LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f)
    } else {
        LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f)
    }

    private fun splitterParams(): LinearLayout.LayoutParams = if (isWideLayout()) {
        LinearLayout.LayoutParams(dp(1), LinearLayout.LayoutParams.MATCH_PARENT)
    } else {
        LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(1))
    }

    private data class EditorPane(
        val view: LinearLayout,
        val title: TextView,
        val badge: TextView,
        val output: TextView,
        val loadingRow: LinearLayout,
        val loadingLabel: TextView
    )

    private fun buildEditorPane(initialTitle: String, badgeText: String): EditorPane {
        val pane = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(colorBgEditor)
        }
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundColor(colorBgPanel)
            setPadding(dp(12), dp(6), dp(12), dp(6))
        }
        val titleView = TextView(this).apply {
            text = initialTitle
            setTextColor(colorTextPrimary)
            textSize = 11.2f
            setTypeface(null, Typeface.BOLD)
            maxLines = 1
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        val badgeView = TextView(this).apply {
            text = badgeText
            setTextColor(colorTextDim)
            textSize = 10f
            typeface = Typeface.MONOSPACE
            maxLines = 1
        }
        header.addView(titleView)
        header.addView(badgeView)
        pane.addView(header)
        pane.addView(hDivider())

        val loadingRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundColor(colorBgControl)
            setPadding(dp(12), dp(9), dp(12), dp(9))
            visibility = View.GONE
        }
        val spinner = ProgressBar(this, null, android.R.attr.progressBarStyleSmall).apply {
            isIndeterminate = true
            indeterminateTintList = ColorStateList.valueOf(colorTextPrimary)
            layoutParams = LinearLayout.LayoutParams(dp(16), dp(16)).apply { marginEnd = dp(10) }
        }
        val loadingLabel = TextView(this).apply {
            text = "Processing..."
            setTextColor(colorTextSecondary)
            textSize = 11f
            typeface = Typeface.MONOSPACE
        }
        loadingRow.addView(spinner)
        loadingRow.addView(loadingLabel)
        pane.addView(loadingRow)

        val scroll = ScrollView(this).apply {
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
            )
            setPadding(dp(12), dp(10), dp(12), dp(10))
            clipToPadding = false
        }
        val outputView = TextView(this).apply {
            setTextColor(colorCodeDefault)
            textSize = 11.2f
            typeface = Typeface.MONOSPACE
            setLineSpacing(dp(2).toFloat(), 1f)
            setTextIsSelectable(true)
        }
        scroll.addView(outputView)
        pane.addView(scroll)
        return EditorPane(pane, titleView, badgeView, outputView, loadingRow, loadingLabel)
    }

    private fun makeSectionHeader(label: String): TextView = TextView(this).apply {
        text = label
        setTextColor(colorTextSecondary)
        textSize = 10f
        setTypeface(null, Typeface.BOLD)
        maxLines = 1
    }

    private fun makeKvRow(label: String, value: String): Pair<LinearLayout, TextView> {
        val row = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, dp(3), 0, dp(3))
        }
        val lbl = TextView(this).apply {
            text = label
            setTextColor(colorTextSecondary)
            textSize = 10.5f
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        val valView = TextView(this).apply {
            text = value
            setTextColor(colorTextPrimary)
            textSize = 10.5f
            typeface = Typeface.MONOSPACE
            gravity = Gravity.END
            maxLines = 1
        }
        row.addView(lbl)
        row.addView(valView)
        return row to valView
    }

    private fun makeToolbarButton(
        label: String,
        bg: Int,
        stroke: Int,
        textColor: Int,
        onClick: () -> Unit
    ): TextView = TextView(this).apply {
        text = label
        setTextColor(textColor)
        textSize = 11f
        setTypeface(null, Typeface.BOLD)
        gravity = Gravity.CENTER
        maxLines = 1
        isClickable = true
        isFocusable = true
        background = flatBox(bg, stroke, dp(3))
        setPadding(dp(12), dp(6), dp(12), dp(6))
        setOnClickListener { onClick() }
    }

    // ── Syntax Highlighting (ONLY inside code editor panes) ──────────────────
    private fun highlightDisasm(src: String): CharSequence {
        val sb = SpannableStringBuilder(src)
        val lines = src.split('\n')
        var offset = 0
        for (line in lines) {
            val len = line.length
            when {
                line.startsWith("===") ->
                    sb.setSpan(ForegroundColorSpan(synFunction), offset, offset + len, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                line.startsWith(";") ->
                    sb.setSpan(ForegroundColorSpan(synComment), offset, offset + len, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                line.startsWith("0x") && len > 20 -> {
                    val endAddr = line.indexOf(' ').takeIf { it > 0 } ?: 10
                    sb.setSpan(ForegroundColorSpan(synAddress), offset, offset + endAddr, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                    val mStart = 20
                    if (mStart < len) {
                        val mEnd = line.indexOf(' ', mStart).takeIf { it > mStart } ?: len
                        sb.setSpan(ForegroundColorSpan(synMnemonic), offset + mStart, offset + mEnd, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                        if (mEnd < len) {
                            val operandPart = line.substring(mEnd)
                            val operandBase = offset + mEnd
                            hexNumRegex.findAll(operandPart).forEach { m ->
                                sb.setSpan(ForegroundColorSpan(synNumber), operandBase + m.range.first, operandBase + m.range.last + 1, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                            }
                            regRegex.findAll(operandPart).forEach { m ->
                                sb.setSpan(ForegroundColorSpan(synType), operandBase + m.range.first, operandBase + m.range.last + 1, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                            }
                        }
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
            if (trim.startsWith("//") || trim.startsWith("/*") || trim.startsWith("*")) {
                sb.setSpan(ForegroundColorSpan(synComment), offset, offset + len, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
            } else {
                if (trim.startsWith("#include")) {
                    val hashIdx = line.indexOf('#')
                    sb.setSpan(ForegroundColorSpan(synKeyword), offset + hashIdx, offset + hashIdx + 8, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                }
                cppKeywordRegex.findAll(line).forEach { m ->
                    sb.setSpan(ForegroundColorSpan(synKeyword), offset + m.range.first, offset + m.range.last + 1, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                }
                cppTypeRegex.findAll(line).forEach { m ->
                    sb.setSpan(ForegroundColorSpan(synType), offset + m.range.first, offset + m.range.last + 1, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                }
                cppFuncRegex.findAll(line).forEach { m ->
                    sb.setSpan(ForegroundColorSpan(synFunction), offset + m.range.first, offset + m.range.last + 1, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                }
                hexNumRegex.findAll(line).forEach { m ->
                    sb.setSpan(ForegroundColorSpan(synNumber), offset + m.range.first, offset + m.range.last + 1, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                }
                strRegex.findAll(line).forEach { m ->
                    sb.setSpan(ForegroundColorSpan(synString), offset + m.range.first, offset + m.range.last + 1, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                }
                val commentIdx = line.indexOf("//")
                if (commentIdx >= 0) {
                    sb.setSpan(ForegroundColorSpan(synComment), offset + commentIdx, offset + len, Spannable.SPAN_EXCLUSIVE_EXCLUSIVE)
                }
            }
            offset += len + 1
        }
        return sb
    }

    private fun updateStatusBar(state: String) {
        statusDotView.text = state
        val translatedPart = if (lastTranslatedCount.isNotEmpty()) "  |  $lastTranslatedCount translated" else ""
        statusTextView.text = "  |  arm64-v8a$translatedPart  |  $lastTrapCount traps  |  v$sdkVer"
    }

    private fun updateTrapsFromReport(report: String) {
        val tm = Regex("Translated:\\s*(\\d+)").find(report)
        if (tm != null) lastTranslatedCount = tm.groupValues[1]
        val m = Regex("Unsupported:\\s*(\\d+)").find(report)
        if (m != null) {
            val count = m.groupValues[1]
            lastTrapCount = count
            railTrapsValue.text = count
            val clean = count.toLongOrNull() == 0L
            updateStatusBar(if (clean) "Ready" else "Review required")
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
        tabContainers.forEachIndexed { i, container ->
            val selected = (i == tab)
            container.setBackgroundColor(if (selected) colorBgEditor else colorBgPanel)
            tabTopBars[i].setBackgroundColor(if (selected) colorTabIndicator else Color.TRANSPARENT)
            tabItems[i].setTextColor(if (selected) colorTextPrimary else colorTextSecondary)
        }

        val path = selectedFilePath
        if (tab == 0) {
            dualPaneContainer.visibility = View.VISIBLE
            singlePaneCard.visibility = View.GONE
            updateStatusBar("Working...")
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
                    leftPaneLoadingRow.visibility = View.GONE
                    rightPaneLoadingRow.visibility = View.GONE
                    if (summary.startsWith("=== ISO9660")) {
                        leftPaneTitle.text = "ISO9660 Disc Summary"
                        leftPaneBadge.text = "ISO/BIN"
                        rightPaneTitle.text = "Next Step"
                        rightPaneBadge.text = "BOOT2"
                        leftPaneOutput.text = summary
                        rightPaneOutput.text = "Click \"Extract BOOT2\" in the toolbar to stream and statically recompile the main PS2 executable."
                        updateStatusBar("Ready")
                    } else {
                        leftPaneTitle.text = "R5900 Disassembly"
                        leftPaneBadge.text = if (selectedBootElfName.isNotBlank()) selectedBootElfName else "LIVE DECODE"
                        rightPaneTitle.text = "C++20 Static Recomp Output"
                        rightPaneBadge.text = "ps2_recomp_out.cpp"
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
        singlePaneTitle.text = when (tab) {
            1 -> "R5900 Disassembly"
            2 -> "C++20 Code (24 KB Preview — Export .cpp for full file)"
            3 -> "Unsupported R5900 Instructions · Review Before Porting"
            else -> "Vulkan Capabilities & Profiler Telemetry"
        }
        singlePaneBadge.text = when (tab) {
            1 -> "R5900"
            2 -> "C++20"
            3 -> "TRAPS"
            else -> "VULKAN"
        }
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
            showSingleMessage("Notice", "Pick an .iso or raw .bin disc image first using \"Open ISO/ELF\".")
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
                    heroMetaView.text = "$bootName • ${formatSize(outFile.length())}"
                    modeChipView.text = "ELF32 • R5900"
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
        singlePaneBadge.text = "OUTPUT"
        singlePaneOutput.text = message
    }

    private fun showSingleLoading(title: String, status: String) {
        dualPaneContainer.visibility = View.GONE
        singlePaneCard.visibility = View.VISIBLE
        singlePaneTitle.text = title
        singlePaneBadge.text = "BUSY"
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
            showSingleLoading("Opening File", "Opening file via zero-copy descriptor...")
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
                            val metaSuffix = if (selectedBootElfName.isNotEmpty()) "$selectedBootElfName • ${formatSize(sizeBytes)}" else "${formatSize(sizeBytes)} • ISO/BIN Disc"
                            heroMetaView.text = metaSuffix
                            modeChipView.text = "ZERO-COPY • R5900"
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

    private fun flatBox(fill: Int, stroke: Int, radiusPx: Int): GradientDrawable =
        GradientDrawable().apply {
            shape = GradientDrawable.RECTANGLE
            cornerRadius = radiusPx.toFloat()
            setColor(fill)
            if (stroke != Color.TRANSPARENT) setStroke(dp(1), stroke)
        }

    private fun hDivider(): View = View(this).apply {
        setBackgroundColor(colorBorder)
        layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(1))
    }

    private fun vDivider(): View = View(this).apply {
        setBackgroundColor(colorBorder)
        layoutParams = LinearLayout.LayoutParams(dp(1), LinearLayout.LayoutParams.MATCH_PARENT)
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
