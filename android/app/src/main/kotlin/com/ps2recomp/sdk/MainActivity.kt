package com.ps2recomp.sdk

import android.app.Activity
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.content.res.ColorStateList
import android.content.res.Configuration
import android.graphics.Bitmap
import android.graphics.Color
import android.graphics.ColorMatrix
import android.graphics.ColorMatrixColorFilter
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Bundle
import android.os.ParcelFileDescriptor
import android.provider.OpenableColumns
import android.text.Editable
import android.text.Spannable
import android.text.SpannableStringBuilder
import android.text.TextWatcher
import android.text.style.ForegroundColorSpan
import android.view.Gravity
import android.view.MotionEvent
import android.view.KeyEvent
import android.view.View
import android.view.inputmethod.EditorInfo
import android.widget.Button
import android.widget.EditText
import android.widget.HorizontalScrollView
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.PopupMenu
import android.widget.ProgressBar
import android.widget.ScrollView
import android.widget.TextView
import androidx.appcompat.app.AlertDialog
import androidx.appcompat.app.AppCompatActivity
import java.io.File
import java.util.concurrent.Executors
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

/**
 * PS2 ELF Recomp SDK — Windows Dark Monochrome IDE UI (v0.7.1).
 * Neutral matte-charcoal desktop chrome inspired by Visual Studio / Windows 11 Dark.
 * Zero colored UI accents on chrome; color is reserved exclusively for syntax highlighting
 * inside code panes. Includes real dropdown PopupMenus, one-tap Copy buttons,
 * live Search/Filter box, horizontal scrolling with line-number gutters, grayscale logo fix,
 * and Traps report (.txt) export.
 */
class MainActivity : AppCompatActivity() {

    private external fun nativeGetSdkVersion(): String
    private external fun nativeGetGpuBadge(): String
    private external fun nativeInspectTab(path: String, tab: Int): String
    private external fun nativeExportCpp(path: String): String
    private external fun nativeProbeVulkanAndPerf(): String
    private external fun nativeGetLastFramebufferArgb(): IntArray?
    private external fun nativeExtractBootElf(isoPath: String, outPath: String): String
    private external fun nativeHomebrewLoadElf(path: String): String
    private external fun nativeHomebrewLoadDemoElf(): String
    private external fun nativeHomebrewCanRun(): Boolean
    private external fun nativeHomebrewStart(): Boolean
    private external fun nativeHomebrewPause()
    private external fun nativeHomebrewResume()
    private external fun nativeHomebrewStop()
    private external fun nativeHomebrewRestart(): Boolean
    private external fun nativeHomebrewStepFrame(maxSteps: Int): Boolean
    private external fun nativeHomebrewGetFramebufferArgb(): IntArray?
    private external fun nativeHomebrewSetPadMask(mask: Int)
    private external fun nativeHomebrewConfigure(width: Int, height: Int, aspectMode: String): Boolean
    private external fun nativeHomebrewGetStatus(): String
    private external fun nativeHomebrewGetDebugLog(filter: String): String
    private external fun nativeHomebrewClearLog()
    private external fun nativeHomebrewGetPerfReport(): String
    private external fun nativeHomebrewRunTestSuite(): String

    private var homelabRunning = false
    private var homelabUserPaused = false
    private var homelabPadMask = 0
    private val homelabPreviewHandler = android.os.Handler(android.os.Looper.getMainLooper())
    private var homelabLoopRunnable: Runnable? = null

    private lateinit var heroTitleView: TextView
    private lateinit var heroMetaView: TextView
    private lateinit var modeChipView: TextView
    private lateinit var gpuBadgeView: TextView
    private lateinit var statusTextView: TextView
    private lateinit var statusDotView: TextView
    private lateinit var railTrapsValue: TextView
    private lateinit var railContainer: LinearLayout
    private lateinit var searchInput: EditText
    private lateinit var searchClearBtn: TextView

    private lateinit var dualPaneContainer: LinearLayout
    private lateinit var paneSplitter: View
    private lateinit var singlePaneCard: LinearLayout

    private lateinit var leftPane: EditorPane
    private lateinit var rightPane: EditorPane
    private lateinit var singlePane: EditorPane
    private lateinit var fbPreviewContainer: LinearLayout
    private lateinit var fbPreviewImage: ImageView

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
    private var lastTrapsReport: String = ""
    private var pendingProjectCpp: String = ""
    private var lastTranslatedCount: String = ""
    private var lastTrapCount: String = "0"
    private var sdkVer: String = "0.9.7"
    private var currentFilter: String = ""

    // ── Monochrome IDE Chrome Palette (zero color accents on chrome) ──────────
    private val colorBgEditor = Color.parseColor("#181818")
    private val colorBgPanel = Color.parseColor("#1F1F1F")
    private val colorBgControl = Color.parseColor("#252525")
    private val colorBgPrimaryBtn = Color.parseColor("#323232")
    private val colorBgStatus = Color.parseColor("#141414")
    private val colorBorder = Color.parseColor("#2D2D2D")
    private val colorBorderStrong = Color.parseColor("#3D3D3D")
    private val colorBorderPrimaryBtn = Color.parseColor("#6E6E6E")
    private val colorTabIndicator = Color.parseColor("#D4D4D4")
    private val colorTextPrimary = Color.parseColor("#E6E6E6")
    private val colorTextBright = Color.parseColor("#F4F4F4")
    private val colorTextSecondary = Color.parseColor("#9E9E9E")
    private val colorTextDim = Color.parseColor("#6E6E6E")
    private val colorLineNum = Color.parseColor("#525252")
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
            setPadding(dp(10), dp(6), dp(10), dp(4))
        }
        titleBar.addView(ImageView(this).apply {
            setImageResource(R.drawable.app_logo)
            scaleType = ImageView.ScaleType.FIT_CENTER
            colorFilter = ColorMatrixColorFilter(ColorMatrix().apply { setSaturation(0f) })
            layoutParams = LinearLayout.LayoutParams(dp(20), dp(20)).apply {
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

        // ── 2. Desktop Menu Strip (real PopupMenus) ──────────────────────────
        val menuStrip = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundColor(colorBgEditor)
            setPadding(dp(8), dp(0), dp(8), dp(4))
        }
        menuStrip.addView(makeMenuAnchor("File") { showFileMenu(it) })
        menuStrip.addView(makeMenuAnchor("Build") { showBuildMenu(it) })
        menuStrip.addView(makeMenuAnchor("Tools") { showToolsMenu(it) })
        menuStrip.addView(makeMenuAnchor("Vulkan") { showVulkanMenu(it) })
        menuStrip.addView(makeMenuAnchor("Help") { showHelpMenu(it) })
        root.addView(menuStrip)
        root.addView(hDivider())

        // ── 3. Slim Flat Toolbar ─────────────────────────────────────────────
        val toolbar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundColor(colorBgPanel)
            setPadding(dp(10), dp(6), dp(10), dp(6))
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
        // Refined dark elevated primary button (no glaring white block)
        actionRow.addView(makeToolbarButton("Export .cpp", colorBgPrimaryBtn, colorBorderPrimaryBtn, colorTextBright) { exportCpp() })
        actionRow.addView(spacer(dp(6)))
        actionRow.addView(makeToolbarButton("Reset", colorBgControl, colorBorderStrong, colorTextSecondary) { resetToDemo() })
        actionScroll.addView(actionRow)
        toolbar.addView(actionScroll)

        // Search / Filter Box (right side of toolbar)
        val searchBox = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            background = flatBox(colorBgEditor, colorBorderStrong, dp(3))
            setPadding(dp(8), dp(2), dp(6), dp(2))
            layoutParams = LinearLayout.LayoutParams(
                if (isWideLayout()) dp(205) else dp(130),
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { marginStart = dp(8) }
        }
        searchInput = EditText(this).apply {
            hint = "Search symbols..."
            setHintTextColor(colorTextDim)
            setTextColor(colorTextPrimary)
            textSize = 10.8f
            typeface = Typeface.MONOSPACE
            isSingleLine = true
            background = null
            imeOptions = EditorInfo.IME_ACTION_SEARCH
            setPadding(0, dp(3), 0, dp(3))
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
            addTextChangedListener(object : TextWatcher {
                override fun beforeTextChanged(s: CharSequence?, start: Int, count: Int, after: Int) {}
                override fun onTextChanged(s: CharSequence?, start: Int, before: Int, count: Int) {}
                override fun afterTextChanged(s: Editable?) {
                    val q = s?.toString()?.trim() ?: ""
                    searchClearBtn.visibility = if (q.isNotEmpty()) View.VISIBLE else View.GONE
                    applyFilterToVisiblePanes(q)
                }
            })
        }
        searchClearBtn = TextView(this).apply {
            text = "×"
            setTextColor(colorTextSecondary)
            textSize = 13f
            visibility = View.GONE
            isClickable = true
            isFocusable = true
            setPadding(dp(4), 0, dp(2), 0)
            setOnClickListener { searchInput.setText("") }
        }
        searchBox.addView(searchInput)
        searchBox.addView(searchClearBtn)
        toolbar.addView(searchBox)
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
            layoutParams = LinearLayout.LayoutParams(dp(190), LinearLayout.LayoutParams.MATCH_PARENT)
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

        railInner.addView(makeSectionHeader("▾ RUNTIME").apply { setPadding(0, dp(10), 0, dp(4)) })
        railInner.addView(makeKvRow("EE RAM", "32 MB").first)
        railInner.addView(makeKvRow("VU0/VU1", "Ready").first)
        railInner.addView(makeKvRow("GS Mode", "640×448").first)
        val trapsPair = makeKvRow("Traps", "0")
        railTrapsValue = trapsPair.second
        railInner.addView(trapsPair.first)
        railInner.addView(makeKvRow("Target", "arm64-v8a").first)

        railInner.addView(View(this).apply { layoutParams = LinearLayout.LayoutParams(1, dp(10)) })
        railInner.addView(hDivider())

        railInner.addView(makeSectionHeader("▾ ENGINE").apply { setPadding(0, dp(10), 0, dp(4)) })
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
                layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(2))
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

        dualPaneContainer = LinearLayout(this).apply {
            orientation = if (isWideLayout()) LinearLayout.HORIZONTAL else LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f)
        }

        leftPane = buildEditorPane("R5900 Disassembly", "LIVE DECODE", PaneKind.DISASM)
        paneSplitter = View(this).apply {
            setBackgroundColor(colorBorder)
            layoutParams = splitterParams()
        }
        rightPane = buildEditorPane("C++20 Static Recomp Output", "ps2_recomp_out.cpp", PaneKind.CPP)

        dualPaneContainer.addView(leftPane.view, paneParams())
        dualPaneContainer.addView(paneSplitter)
        dualPaneContainer.addView(rightPane.view, paneParams())
        editorColumn.addView(dualPaneContainer)

        singlePane = buildEditorPane("Console Output", "v$sdkVer", PaneKind.PLAIN)
        singlePaneCard = singlePane.view

        fbPreviewContainer = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(colorBgPanel)
            setPadding(dp(12), dp(8), dp(12), dp(8))
            visibility = View.GONE
        }
        fbPreviewContainer.addView(TextView(this).apply {
            text = "GS Framebuffer Preview • 640×448 RGBA32  (P3 · P2 · P1 · VRAM Checker · CLUT4 · Alpha)"
            setTextColor(colorTextSecondary)
            textSize = 10f
            typeface = Typeface.MONOSPACE
            setPadding(0, 0, 0, dp(6))
        })
        fbPreviewImage = ImageView(this).apply {
            scaleType = ImageView.ScaleType.FIT_CENTER
            adjustViewBounds = true
            background = flatBox(Color.parseColor("#121418"), colorBorderStrong, dp(2))
            layoutParams = LinearLayout.LayoutParams(
                if (isWideLayout()) dp(380) else LinearLayout.LayoutParams.MATCH_PARENT,
                dp(210)
            )
        }
        fbPreviewContainer.addView(fbPreviewImage)
        // Insert right below header divider & loadingRow (index 3)
        fbPreviewContainer.addView(hDivider().apply {
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, dp(1)
            ).apply { topMargin = dp(8) }
        })
        singlePaneCard.addView(fbPreviewContainer, 3)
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

    override fun onPause() {
        if (homelabRunning && !homelabUserPaused) {
            nativeHomebrewPause()
            stopHomebrewLoop()
        }
        super.onPause()
    }

    override fun onResume() {
        super.onResume()
        if (homelabRunning && !homelabUserPaused) {
            nativeHomebrewResume()
        }
    }

    override fun onTrimMemory(level: Int) {
        super.onTrimMemory(level)
        if (level >= TRIM_MEMORY_RUNNING_LOW && homelabRunning) {
            nativeHomebrewPause()
            stopHomebrewLoop()
            homelabRunning = false
        }
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent?): Boolean {
        val bit = mapKeyToPs2Pad(keyCode)
        if (bit != 0) {
            homelabPadMask = homelabPadMask or bit
            nativeHomebrewSetPadMask(homelabPadMask)
            return true
        }
        return super.onKeyDown(keyCode, event)
    }

    override fun onKeyUp(keyCode: Int, event: KeyEvent?): Boolean {
        val bit = mapKeyToPs2Pad(keyCode)
        if (bit != 0) {
            homelabPadMask = homelabPadMask and bit.inv()
            nativeHomebrewSetPadMask(homelabPadMask)
            return true
        }
        return super.onKeyUp(keyCode, event)
    }

    override fun onDestroy() {
        stopHomebrewLoop()
        nativeHomebrewStop()
        closeCurrentFd()
        worker.shutdownNow()
        super.onDestroy()
    }

    // ── Desktop Dropdown Menus ───────────────────────────────────────────────
    private fun makeMenuAnchor(label: String, onOpen: (View) -> Unit): TextView = TextView(this).apply {
        text = label
        setTextColor(colorTextSecondary)
        textSize = 11f
        isClickable = true
        isFocusable = true
        setPadding(dp(8), dp(3), dp(8), dp(3))
        setOnClickListener { onOpen(it) }
    }

    private fun showFileMenu(anchor: View) {
        PopupMenu(this, anchor).apply {
            menu.add(0, 1, 0, "Open ISO / BIN / ELF...")
            menu.add(0, 2, 1, "Export C++20 (.cpp)...")
            menu.add(0, 3, 2, "Export CMake Project (.zip)...")
            menu.add(0, 4, 3, "Export Traps Report (.txt)...")
            menu.add(0, 5, 4, "Reset to Demo ELF")
            setOnMenuItemClickListener { item ->
                when (item.itemId) {
                    1 -> openFilePicker()
                    2 -> exportCpp()
                    3 -> exportProjectZip()
                    4 -> exportTrapsReport()
                    5 -> resetToDemo()
                }
                true
            }
            show()
        }
    }

    private fun showBuildMenu(anchor: View) {
        PopupMenu(this, anchor).apply {
            menu.add(0, 1, 0, "Extract BOOT2 from ISO/BIN")
            menu.add(0, 2, 1, "Refresh Active View")
            setOnMenuItemClickListener { item ->
                when (item.itemId) {
                    1 -> extractBootElfFromSelectedIso()
                    2 -> refreshTab(activeTab)
                }
                true
            }
            show()
        }
    }

    private fun showToolsMenu(anchor: View) {
        PopupMenu(this, anchor).apply {
            menu.add(0, 1, 0, "Copy Active Output")
            menu.add(0, 2, 1, "Open Traps Report")
            menu.add(0, 3, 2, "Focus Search / Filter")
            menu.add(0, 4, 3, "Clear Search Filter")
            menu.add(0, 5, 4, "Homebrew Lab (ELF Runtime)")
            menu.add(0, 6, 5, "Game Preview Window")
            menu.add(0, 7, 6, "Run Homebrew Test Suite (11)")
            menu.add(0, 8, 7, "Debug Console (Filtered)")
            menu.add(0, 9, 8, "Real Performance Monitor")
            setOnMenuItemClickListener { item ->
                when (item.itemId) {
                    1 -> {
                        val text = if (activeTab == 0) leftPane.rawText else singlePane.rawText
                        copyToClipboard("PS2SDK Output", text)
                    }
                    2 -> refreshTab(3)
                    3 -> searchInput.requestFocus()
                    4 -> searchInput.setText("")
                    5 -> openHomebrewLabDialog()
                    6 -> openGamePreviewDialog()
                    7 -> runHomebrewTestSuiteDialog()
                    8 -> openDebugConsoleDialog()
                    9 -> openPerfMonitorDialog()
                }
                true
            }
            show()
        }
    }

    private fun showVulkanMenu(anchor: View) {
        PopupMenu(this, anchor).apply {
            menu.add(0, 1, 0, "Probe Vulkan GPU & Perf")
            setOnMenuItemClickListener {
                refreshTab(4)
                true
            }
            show()
        }
    }

    private fun showHelpMenu(anchor: View) {
        PopupMenu(this, anchor).apply {
            menu.add(0, 1, 0, "About PS2 ELF Recomp SDK")
            setOnMenuItemClickListener {
                AlertDialog.Builder(this@MainActivity)
                    .setTitle("PS2 ELF Recomp SDK v$sdkVer")
                    .setMessage(
                        "Static recompilation SDK & ARM64 workbench.\n\n" +
                            "• Reads local user-owned ISO/BIN/ELF32\n" +
                            "• Zero-copy ISO9660 BOOT2 extraction\n" +
                            "• R5900 / MMI / COP1 / VU0 decode & C++20 export\n" +
                            "• Honest unsupported instruction reporting (no silent NOPs)\n\n" +
                            "Target: arm64-v8a (Android 10 / Samsung DeX)"
                    )
                    .setPositiveButton("Close", null)
                    .show()
                true
            }
            show()
        }
    }

    private fun resetToDemo() {
        closeCurrentFd()
        selectedFilePath = ""
        selectedGameTitle = ""
        selectedBootElfName = ""
        lastTranslatedCount = ""
        lastTrapCount = "0"
        lastTrapsReport = ""
        heroTitleView.text = "demo_cleanroom.elf"
        heroMetaView.text = "Built-in clean-room ELF32"
        modeChipView.text = "ELF32 • R5900"
        railTrapsValue.text = "0"
        searchInput.setText("")
        refreshTab(activeTab)
    }

    private fun copyToClipboard(label: String, text: String) {
        if (text.isEmpty()) {
            updateStatusBar("Nothing to copy")
            return
        }
        val cm = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
        cm.setPrimaryClip(ClipData.newPlainText(label, text))
        val lines = text.count { it == '\n' } + 1
        updateStatusBar("Copied ($lines lines)")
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

    private enum class PaneKind { DISASM, CPP, PLAIN }

    private data class EditorPane(
        val view: LinearLayout,
        val title: TextView,
        val badge: TextView,
        val lineNumbers: TextView,
        val output: TextView,
        val loadingRow: LinearLayout,
        val loadingLabel: TextView,
        var kind: PaneKind = PaneKind.PLAIN,
        var rawText: String = ""
    )

    private fun buildEditorPane(initialTitle: String, badgeText: String, kind: PaneKind): EditorPane {
        val pane = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(colorBgEditor)
        }
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundColor(colorBgPanel)
            setPadding(dp(10), dp(5), dp(8), dp(5))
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
            textSize = 9.8f
            typeface = Typeface.MONOSPACE
            maxLines = 1
            setPadding(0, 0, dp(8), 0)
        }
        val copyBtn = TextView(this).apply {
            text = "Copy"
            setTextColor(colorTextSecondary)
            textSize = 9.8f
            background = flatBox(colorBgControl, colorBorderStrong, dp(2))
            setPadding(dp(7), dp(2), dp(7), dp(2))
            isClickable = true
            isFocusable = true
        }
        header.addView(titleView)
        header.addView(badgeView)
        header.addView(copyBtn)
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

        val vScroll = ScrollView(this).apply {
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f)
        }
        val codeRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(8), 0, dp(10))
        }
        val lineNumView = TextView(this).apply {
            setTextColor(colorLineNum)
            textSize = 11f
            typeface = Typeface.MONOSPACE
            gravity = Gravity.END
            setLineSpacing(dp(2).toFloat(), 1f)
            setPadding(dp(8), 0, dp(8), 0)
        }
        val gutterDivider = View(this).apply {
            setBackgroundColor(colorBorder)
            layoutParams = LinearLayout.LayoutParams(dp(1), LinearLayout.LayoutParams.MATCH_PARENT)
        }
        val hScroll = object : HorizontalScrollView(this) {
            override fun onGenericMotionEvent(event: MotionEvent): Boolean {
                if (event.action == MotionEvent.ACTION_SCROLL) {
                    val vAxis = event.getAxisValue(MotionEvent.AXIS_VSCROLL)
                    val hAxis = event.getAxisValue(MotionEvent.AXIS_HSCROLL)
                    if (vAxis != 0f && hAxis == 0f) {
                        // Let the outer vertical ScrollView handle mouse-wheel scrolling.
                        return false
                    }
                }
                return super.onGenericMotionEvent(event)
            }
        }.apply {
            isHorizontalScrollBarEnabled = true
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        val outputView = TextView(this).apply {
            setTextColor(colorCodeDefault)
            textSize = 11f
            typeface = Typeface.MONOSPACE
            setLineSpacing(dp(2).toFloat(), 1f)
            setHorizontallyScrolling(true)
            setTextIsSelectable(true)
            setPadding(dp(10), 0, dp(16), 0)
        }
        hScroll.addView(outputView)
        codeRow.addView(lineNumView)
        codeRow.addView(gutterDivider)
        codeRow.addView(hScroll)
        vScroll.addView(codeRow)
        pane.addView(vScroll)

        val ep = EditorPane(pane, titleView, badgeView, lineNumView, outputView, loadingRow, loadingLabel, kind, "")
        copyBtn.setOnClickListener {
            copyToClipboard(titleView.text.toString(), ep.rawText)
        }
        return ep
    }

    private fun renderPane(pane: EditorPane, raw: String, kind: PaneKind) {
        pane.rawText = raw
        pane.kind = kind
        val display = if (currentFilter.isEmpty()) {
            raw
        } else {
            val q = currentFilter.lowercase()
            val matched = raw.lines().filter { it.lowercase().contains(q) }
            if (matched.isEmpty()) "// No lines matching \"$currentFilter\"" else matched.joinToString("\n")
        }
        pane.output.text = when (kind) {
            PaneKind.DISASM -> highlightDisasm(display)
            PaneKind.CPP -> highlightCpp(display)
            PaneKind.PLAIN -> display
        }
        val lineCount = if (display.isEmpty()) 0 else display.count { it == '\n' } + 1
        if (lineCount == 0 || lineCount > 4000) {
            pane.lineNumbers.text = ""
        } else {
            val sb = StringBuilder(lineCount * 5)
            for (i in 1..lineCount) {
                if (i > 1) sb.append('\n')
                sb.append(i)
            }
            pane.lineNumbers.text = sb.toString()
        }
    }

    private fun applyFilterToVisiblePanes(query: String) {
        currentFilter = query
        if (activeTab == 0) {
            renderPane(leftPane, leftPane.rawText, leftPane.kind)
            renderPane(rightPane, rightPane.rawText, rightPane.kind)
        } else {
            renderPane(singlePane, singlePane.rawText, singlePane.kind)
        }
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
        lastTrapsReport = report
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
            leftPane.loadingLabel.text = "Decoding R5900 instructions..."
            leftPane.loadingRow.visibility = View.VISIBLE
            renderPane(leftPane, "", PaneKind.DISASM)
            rightPane.loadingLabel.text = "Generating C++20 static recomp..."
            rightPane.loadingRow.visibility = View.VISIBLE
            renderPane(rightPane, "", PaneKind.CPP)
            worker.execute {
                val summary = nativeInspectTab(path, 0)
                val disasmOrSummary = if (summary.startsWith("=== ISO9660")) summary else nativeInspectTab(path, 1)
                val cppOrSummary = if (summary.startsWith("=== ISO9660")) summary else nativeInspectTab(path, 2)
                val trapsReport = if (summary.startsWith("=== ISO9660")) "" else nativeInspectTab(path, 3)
                runOnUiThread {
                    leftPane.loadingRow.visibility = View.GONE
                    rightPane.loadingRow.visibility = View.GONE
                    if (summary.startsWith("=== ISO9660")) {
                        leftPane.title.text = "ISO9660 Disc Summary"
                        leftPane.badge.text = "ISO/BIN"
                        rightPane.title.text = "Next Step"
                        rightPane.badge.text = "BOOT2"
                        renderPane(leftPane, summary, PaneKind.PLAIN)
                        renderPane(rightPane, "Click \"Extract BOOT2\" in the toolbar to stream and statically recompile the main PS2 executable.", PaneKind.PLAIN)
                        updateStatusBar("Ready")
                    } else {
                        leftPane.title.text = "R5900 Disassembly"
                        leftPane.badge.text = if (selectedBootElfName.isNotBlank()) selectedBootElfName else "LIVE DECODE"
                        rightPane.title.text = "C++20 Static Recomp Output"
                        rightPane.badge.text = "ps2_recomp_out.cpp"
                        renderPane(leftPane, disasmOrSummary, PaneKind.DISASM)
                        renderPane(rightPane, cppOrSummary, PaneKind.CPP)
                        updateTrapsFromReport(trapsReport)
                    }
                }
            }
            return
        }

        dualPaneContainer.visibility = View.GONE
        singlePaneCard.visibility = View.VISIBLE
        singlePane.title.text = when (tab) {
            1 -> "R5900 Disassembly"
            2 -> "C++20 Code (24 KB Preview — Export .cpp for full file)"
            3 -> "Unsupported R5900 Instructions · Review Before Porting"
            else -> "Vulkan Capabilities & Profiler Telemetry"
        }
        singlePane.badge.text = when (tab) {
            1 -> "R5900"
            2 -> "C++20"
            3 -> "TRAPS"
            else -> "VULKAN"
        }
        singlePane.loadingLabel.text = when (tab) {
            1 -> "Disassembling R5900 code..."
            2 -> "Generating C++20 preview..."
            3 -> "Analyzing R5900 traps & heuristics..."
            else -> "Probing Vulkan GPU capabilities..."
        }
        fbPreviewContainer.visibility = View.GONE
        singlePane.loadingRow.visibility = View.VISIBLE
        renderPane(singlePane, "", PaneKind.PLAIN)
        val kind = when (tab) {
            1 -> PaneKind.DISASM
            2 -> PaneKind.CPP
            else -> PaneKind.PLAIN
        }
        worker.execute {
            val text = if (tab == 4) {
                nativeProbeVulkanAndPerf()
            } else {
                nativeInspectTab(path, tab)
            }
            val fbPixels = if (tab == 4) nativeGetLastFramebufferArgb() else null
            runOnUiThread {
                singlePane.loadingRow.visibility = View.GONE
                if (tab == 4 && fbPixels != null && fbPixels.size == 640 * 448) {
                    val bmp = Bitmap.createBitmap(fbPixels, 640, 448, Bitmap.Config.ARGB_8888)
                    fbPreviewImage.setImageBitmap(bmp)
                    fbPreviewContainer.visibility = View.VISIBLE
                } else {
                    fbPreviewContainer.visibility = View.GONE
                }
                renderPane(singlePane, text, kind)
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
                singlePane.loadingRow.visibility = View.GONE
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

    private fun exportTrapsReport() {
        val path = selectedFilePath
        showSingleLoading("Export Traps Report", "Generating unsupported R5900 instruction report...")
        worker.execute {
            val report = if (lastTrapsReport.isNotEmpty()) lastTrapsReport else nativeInspectTab(path, 3)
            lastTrapsReport = report
            runOnUiThread {
                val fileName = if (selectedBootElfName.isNotBlank()) {
                    "${selectedBootElfName}_traps_v$sdkVer.txt"
                } else {
                    "ps2_traps_v$sdkVer.txt"
                }
                val intent = Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
                    addCategory(Intent.CATEGORY_OPENABLE)
                    type = "text/plain"
                    putExtra(Intent.EXTRA_TITLE, fileName)
                }
                @Suppress("DEPRECATION")
                startActivityForResult(intent, REQ_SAVE_TRAPS)
            }
        }
    }

    private fun exportProjectZip() {
        val path = selectedFilePath
        showSingleLoading("Export CMake Project", "Generating split C++20 regions & CMakeLists.txt...")
        worker.execute {
            val generated = nativeExportCpp(path)
            if (generated.startsWith("Error:")) {
                runOnUiThread { showSingleMessage("Project Export Error", generated) }
                return@execute
            }
            val report = if (lastTrapsReport.isNotEmpty()) lastTrapsReport else nativeInspectTab(path, 3)
            lastTrapsReport = report
            pendingProjectCpp = generated
            runOnUiThread {
                val slug = makeProjectSlug()
                val intent = Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
                    addCategory(Intent.CATEGORY_OPENABLE)
                    type = "application/zip"
                    putExtra(Intent.EXTRA_TITLE, "${slug}_cmake_v$sdkVer.zip")
                }
                @Suppress("DEPRECATION")
                startActivityForResult(intent, REQ_SAVE_PROJECT_ZIP)
            }
        }
    }

    private fun makeProjectSlug(): String {
        val base = if (selectedGameTitle.isNotBlank()) selectedGameTitle else "ps2_game"
        return base.lowercase()
            .replace(Regex("[^a-z0-9]+"), "_")
            .trim('_')
            .ifEmpty { "ps2_game" }
    }

    private fun writeProjectZip(uri: Uri, cppSource: String, trapsReport: String): Pair<Int, Long> {
        val slug = makeProjectSlug()
        val declRegex = Regex("^void\\s+(region_[0-9a-fA-F]+)\\s*\\(", RegexOption.MULTILINE)
        val regionNames = declRegex.findAll(cppSource).map { it.groupValues[1] }.distinct().toList()

        // Split cppSource cleanly on `void region_` boundaries into ~1500-line chunks
        val chunks = mutableListOf<String>()
        val current = StringBuilder()
        var currentLines = 0
        for (line in cppSource.lineSequence()) {
            if (line.startsWith("void region_") && currentLines >= 1500) {
                chunks.add(current.toString())
                current.clear()
                currentLines = 0
            }
            current.append(line).append('\n')
            currentLines++
        }
        if (current.isNotEmpty()) chunks.add(current.toString())
        if (chunks.isEmpty()) chunks.add(cppSource)

        var totalBytes = 0L
        contentResolver.openOutputStream(uri)?.use { rawOut ->
            ZipOutputStream(rawOut).use { zos ->
                fun putText(entryPath: String, content: String) {
                    val data = content.toByteArray(Charsets.UTF_8)
                    zos.putNextEntry(ZipEntry("$slug/$entryPath"))
                    zos.write(data)
                    zos.closeEntry()
                    totalBytes += data.size
                }

                // Split region files
                val regionFiles = mutableListOf<String>()
                chunks.forEachIndexed { idx, body ->
                    val name = "src/regions/region_%04d.cpp".format(idx + 1)
                    regionFiles.add(name)
                    val wrapped = buildString {
                        append("// Auto-generated by PS2 ELF Recomp SDK v$sdkVer\n")
                        append("#include \"ps2sdk/ee/ee_runtime.hpp\"\n")
                        append("#include <cmath>\n\n")
                        append("namespace ps2_game {\n")
                        append(body)
                        if (!body.contains("}  // namespace ps2_game") && !body.contains("} // namespace ps2_game")) {
                            append("\n}  // namespace ps2_game\n")
                        }
                    }
                    putText(name, wrapped)
                }

                // include/regions.hpp
                val header = buildString {
                    append("#pragma once\n\n")
                    append("#include \"ps2sdk/ee/ee_runtime.hpp\"\n\n")
                    append("namespace ps2_game {\n")
                    regionNames.forEach { fn ->
                        append("void $fn(ps2sdk::ee::EeRuntime& ee);\n")
                    }
                    append("}  // namespace ps2_game\n")
                }
                putText("include/regions.hpp", header)

                // src/main.cpp
                val entryFn = regionNames.firstOrNull() ?: "region_100000"
                val mainCpp = buildString {
                    append("#include \"regions.hpp\"\n")
                    append("#include <iostream>\n\n")
                    append("int main() {\n")
                    append("    ps2sdk::ee::EeRuntime ee;\n")
                    append("    std::cout << \"PS2 Recomp Project: $slug (SDK v$sdkVer)\\n\";\n")
                    append("    // Entry region stub — connect runtime subsystems (DMAC/GS/VIF/Vulkan) here.\n")
                    append("    ps2_game::$entryFn(ee);\n")
                    append("    return 0;\n")
                    append("}\n")
                }
                putText("src/main.cpp", mainCpp)

                // CMakeLists.txt
                val cmake = buildString {
                    append("cmake_minimum_required(VERSION 3.20)\n")
                    append("project(${slug}_recomp LANGUAGES CXX)\n\n")
                    append("set(CMAKE_CXX_STANDARD 20)\n")
                    append("set(CMAKE_CXX_STANDARD_REQUIRED ON)\n\n")
                    append("add_executable(${slug}_recomp\n")
                    append("    src/main.cpp\n")
                    regionFiles.forEach { rf -> append("    $rf\n") }
                    append(")\n\n")
                    append("target_include_directories(${slug}_recomp PRIVATE\n")
                    append("    \${CMAKE_CURRENT_SOURCE_DIR}/include\n")
                    append("    # Point to PS2-ELF-Recomp-SDK runtime/ee/include here\n")
                    append(")\n")
                }
                putText("CMakeLists.txt", cmake)

                // project.json
                val safeTitle = (if (selectedGameTitle.isNotBlank()) selectedGameTitle else slug).replace("\"", "\\\"")
                val safeElf = selectedBootElfName.replace("\"", "\\\"")
                val json = buildString {
                    append("{\n")
                    append("  \"sdk_version\": \"$sdkVer\",\n")
                    append("  \"project_slug\": \"$slug\",\n")
                    append("  \"game_title\": \"$safeTitle\",\n")
                    append("  \"boot_elf\": \"$safeElf\",\n")
                    append("  \"region_files\": ${chunks.size},\n")
                    append("  \"region_functions\": ${regionNames.size},\n")
                    append("  \"translated_instructions\": \"$lastTranslatedCount\",\n")
                    append("  \"unsupported_traps\": \"$lastTrapCount\"\n")
                    append("}\n")
                }
                putText("project.json", json)

                // README.md
                val readme = buildString {
                    append("# $safeTitle — Recompiled Project (SDK v$sdkVer)\n\n")
                    append("- Boot ELF: `$safeElf`\n")
                    append("- Split region files: `${chunks.size}` (`src/regions/region_*.cpp`)\n")
                    append("- Functions declared: `${regionNames.size}` (`include/regions.hpp`)\n")
                    append("- Traps report: `reports/traps_report.txt`\n\n")
                    append("## Build\n")
                    append("Point `CMakeLists.txt` include path to your local `PS2-ELF-Recomp-SDK/runtime/ee/include`, then:\n")
                    append("```bash\n")
                    append("cmake -B build -DCMAKE_BUILD_TYPE=Release\n")
                    append("cmake --build build -j\n")
                    append("```\n")
                }
                putText("README.md", readme)

                // reports/traps_report.txt
                putText("reports/traps_report.txt", trapsReport)
            }
        }
        return chunks.size to totalBytes
    }

    private fun showSingleMessage(title: String, message: String) {
        dualPaneContainer.visibility = View.GONE
        singlePaneCard.visibility = View.VISIBLE
        fbPreviewContainer.visibility = View.GONE
        singlePane.loadingRow.visibility = View.GONE
        singlePane.title.text = title
        singlePane.badge.text = "OUTPUT"
        renderPane(singlePane, message, PaneKind.PLAIN)
    }

    private fun showSingleLoading(title: String, status: String) {
        dualPaneContainer.visibility = View.GONE
        singlePaneCard.visibility = View.VISIBLE
        fbPreviewContainer.visibility = View.GONE
        singlePane.title.text = title
        singlePane.badge.text = "BUSY"
        singlePane.loadingLabel.text = status
        singlePane.loadingRow.visibility = View.VISIBLE
        renderPane(singlePane, "", PaneKind.PLAIN)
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
                        lastTrapsReport = ""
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
                    contentResolver.openOutputStream(uri)?.use { out -> out.write(bytes) }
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
                        updateStatusBar("Exported .cpp")
                    }
                } catch (e: Exception) {
                    runOnUiThread { showSingleMessage("Export Error", "Error exporting file: ${e.message}") }
                }
            }
        } else if (requestCode == REQ_SAVE_PROJECT_ZIP) {
            val cpp = pendingProjectCpp
            val report = lastTrapsReport
            showSingleLoading("Writing Project ZIP", "Packing split C++20 regions, CMakeLists.txt & traps report...")
            worker.execute {
                try {
                    val (chunkCount, totalBytes) = writeProjectZip(uri, cpp, report)
                    runOnUiThread {
                        showSingleMessage(
                            "CMake Project Exported",
                            "Saved multi-file project archive (${formatSize(totalBytes)} uncompressed)\n" +
                                "• Split C++20 files: $chunkCount\n" +
                                "• Includes: CMakeLists.txt, include/regions.hpp, src/main.cpp, project.json, reports/traps_report.txt"
                        )
                        updateStatusBar("Exported project .zip")
                    }
                } catch (e: Exception) {
                    runOnUiThread { showSingleMessage("Project Export Error", "Error writing zip: ${e.message}") }
                }
            }
        } else if (requestCode == REQ_SAVE_TRAPS) {
            val content = lastTrapsReport
            worker.execute {
                try {
                    val bytes = content.toByteArray(Charsets.UTF_8)
                    contentResolver.openOutputStream(uri)?.use { out -> out.write(bytes) }
                    runOnUiThread {
                        showSingleMessage("Traps Export Complete", "Saved traps report (${formatSize(bytes.size.toLong())}):\n\n$content")
                        updateStatusBar("Exported traps .txt")
                    }
                } catch (e: Exception) {
                    runOnUiThread { showSingleMessage("Export Error", "Error saving traps report: ${e.message}") }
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
        private const val REQ_SAVE_TRAPS = 1003
        private const val REQ_SAVE_PROJECT_ZIP = 1004
        init { System.loadLibrary("ps2sdk_native") }
    }

    // ── Homebrew Lab & Game Preview (v0.9.7) ─────────────────────────────────
    private fun mapKeyToPs2Pad(keyCode: Int): Int = when (keyCode) {
        KeyEvent.KEYCODE_BUTTON_A, KeyEvent.KEYCODE_Z -> 1 shl 14       // Cross
        KeyEvent.KEYCODE_BUTTON_B, KeyEvent.KEYCODE_X -> 1 shl 13       // Circle
        KeyEvent.KEYCODE_BUTTON_X, KeyEvent.KEYCODE_A -> 1 shl 15       // Square
        KeyEvent.KEYCODE_BUTTON_Y, KeyEvent.KEYCODE_S -> 1 shl 12       // Triangle
        KeyEvent.KEYCODE_BUTTON_L1, KeyEvent.KEYCODE_Q -> 1 shl 10      // L1
        KeyEvent.KEYCODE_BUTTON_R1, KeyEvent.KEYCODE_E -> 1 shl 11      // R1
        KeyEvent.KEYCODE_BUTTON_L2 -> 1 shl 8                           // L2
        KeyEvent.KEYCODE_BUTTON_R2 -> 1 shl 9                           // R2
        KeyEvent.KEYCODE_BUTTON_START, KeyEvent.KEYCODE_ENTER -> 1 shl 3 // Start
        KeyEvent.KEYCODE_BUTTON_SELECT, KeyEvent.KEYCODE_SPACE -> 1 shl 0 // Select
        KeyEvent.KEYCODE_DPAD_UP -> 1 shl 4
        KeyEvent.KEYCODE_DPAD_RIGHT -> 1 shl 5
        KeyEvent.KEYCODE_DPAD_DOWN -> 1 shl 6
        KeyEvent.KEYCODE_DPAD_LEFT -> 1 shl 7
        else -> 0
    }

    private fun stopHomebrewLoop() {
        homelabLoopRunnable?.let { homelabPreviewHandler.removeCallbacks(it) }
        homelabLoopRunnable = null
    }

    private fun openHomebrewLabDialog() {
        val statusText = TextView(this).apply {
            text = nativeHomebrewGetStatus()
            typeface = Typeface.MONOSPACE
            textSize = 11f
            setTextColor(colorTextPrimary)
            setBackgroundColor(colorBgEditor)
            setPadding(dp(12), dp(10), dp(12), dp(10))
        }
        val scroll = ScrollView(this).apply { addView(statusText) }
        val btnRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(dp(8), dp(8), dp(8), dp(4))
        }
        val runBtn = Button(this).apply {
            text = "Run Game"
            isEnabled = nativeHomebrewCanRun()
        }
        val loadBtn = Button(this).apply { text = "Active ELF" }
        val demoBtn = Button(this).apply { text = "Demo ELF" }
        val stopBtn = Button(this).apply { text = "Stop" }
        demoBtn.setOnClickListener {
            statusText.text = nativeHomebrewLoadDemoElf()
            runBtn.isEnabled = nativeHomebrewCanRun()
        }
        val previewBtn = Button(this).apply { text = "Preview" }

        loadBtn.setOnClickListener {
            if (selectedFilePath.isEmpty()) {
                statusText.text = "ERROR: Open an ELF or ISO/BIN first from the top toolbar."
            } else {
                statusText.text = nativeHomebrewLoadElf(selectedFilePath)
                runBtn.isEnabled = nativeHomebrewCanRun()
            }
        }
        runBtn.setOnClickListener {
            if (nativeHomebrewStart()) {
                homelabRunning = true
                homelabUserPaused = false
                Thread {
                    nativeHomebrewStepFrame(100000)
                    homelabPreviewHandler.post { statusText.text = nativeHomebrewGetStatus() }
                }.start()
            } else {
                statusText.text = nativeHomebrewGetStatus()
            }
        }
        stopBtn.setOnClickListener {
            stopHomebrewLoop()
            nativeHomebrewStop()
            homelabRunning = false
            statusText.text = nativeHomebrewGetStatus()
        }
        previewBtn.setOnClickListener { openGamePreviewDialog() }

        btnRow.addView(loadBtn)
        btnRow.addView(demoBtn)
        btnRow.addView(runBtn)
        btnRow.addView(stopBtn)
        btnRow.addView(previewBtn)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(colorBgPanel)
            addView(btnRow)
            addView(scroll, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(260)))
        }

        AlertDialog.Builder(this)
            .setTitle("Homebrew Lab · Static Recomp Runtime")
            .setView(root)
            .setPositiveButton("Close", null)
            .show()
    }

    private fun openGamePreviewDialog() {
        val img = ImageView(this).apply {
            setBackgroundColor(0xFF101010.toInt())
            scaleType = ImageView.ScaleType.FIT_CENTER
            adjustViewBounds = true
        }
        val info = TextView(this).apply {
            typeface = Typeface.MONOSPACE
            textSize = 10f
            setTextColor(colorTextSecondary)
            setPadding(dp(8), dp(4), dp(8), dp(4))
            text = "640x448 (4:3) • Real Runtime Output"
        }
        val previewBitmap = Bitmap.createBitmap(640, 448, Bitmap.Config.ARGB_8888)
        val renderFrame = {
            val argb = nativeHomebrewGetFramebufferArgb()
            if (argb != null && argb.size == 640 * 448) {
                previewBitmap.setPixels(argb, 0, 640, 0, 0, 640, 448)
                img.setImageBitmap(previewBitmap)
            }
            val lines = nativeHomebrewGetStatus().lines()
            val pick = listOf("State:", "Current PC:", "Instructions Exec:", "Frames Executed:",
                              "Measured FPS:", "MMIO Writes", "EE Syscalls", "Hotspot PC:",
                              "Stall Hint:", "Recent Syscalls", "Last Error:")
            info.text = lines.filter { l -> pick.any { l.startsWith(it) } }
                .joinToString("\n") { it.replace(Regex("\\s+"), " ").trim() }
        }
        val workerActive = java.util.concurrent.atomic.AtomicBoolean(false)
        val startAutoPlay = {
            stopHomebrewLoop()
            if (workerActive.compareAndSet(false, true)) {
                Thread {
                    try {
                        while (homelabRunning && !homelabUserPaused && workerActive.get()) {
                            val keepGoing = nativeHomebrewStepFrame(100000)
                            val done = !keepGoing
                            homelabPreviewHandler.post {
                                renderFrame()
                                if (done) {
                                    homelabRunning = false
                                    workerActive.set(false)
                                }
                            }
                            if (done) break
                            Thread.sleep(4L)
                        }
                    } catch (_: InterruptedException) {
                    } finally {
                        workerActive.set(false)
                    }
                }.apply { isDaemon = true; start() }
            }
        }
        val controls = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        controls.addView(Button(this).apply {
            text = "Play"
            setOnClickListener {
                if (!homelabRunning && nativeHomebrewCanRun()) {
                    nativeHomebrewStart()
                    homelabRunning = true
                }
                homelabUserPaused = false
                if (homelabRunning) startAutoPlay()
                renderFrame()
            }
        })
        controls.addView(Button(this).apply {
            text = "Step"
            setOnClickListener {
                workerActive.set(false)
                stopHomebrewLoop()
                if (!homelabRunning && nativeHomebrewCanRun()) {
                    nativeHomebrewStart()
                    homelabRunning = true
                }
                homelabUserPaused = true
                Thread {
                    nativeHomebrewStepFrame(100000)
                    homelabPreviewHandler.post { renderFrame() }
                }.start()
            }
        })
        controls.addView(Button(this).apply {
            text = "Pause"
            setOnClickListener {
                homelabUserPaused = true
                workerActive.set(false)
                stopHomebrewLoop()
                nativeHomebrewPause()
                renderFrame()
            }
        })
        controls.addView(Button(this).apply {
            text = "Restart"
            setOnClickListener {
                workerActive.set(false)
                stopHomebrewLoop()
                if (nativeHomebrewRestart()) {
                    homelabRunning = true
                    homelabUserPaused = false
                    startAutoPlay()
                }
                renderFrame()
            }
        })
        controls.addView(Button(this).apply {
            text = "Stop"
            setOnClickListener {
                workerActive.set(false)
                stopHomebrewLoop()
                nativeHomebrewStop()
                homelabRunning = false
                renderFrame()
            }
        })

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(colorBgPanel)
            addView(info)
            addView(img, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(260)))
            addView(controls)
        }
        renderFrame()

        AlertDialog.Builder(this)
            .setTitle("Game Preview · Real Execution Output")
            .setView(root)
            .setPositiveButton("Close", null)
            .setOnDismissListener { workerActive.set(false); stopHomebrewLoop() }
            .show()
    }

    private fun runHomebrewTestSuiteDialog() {
        val report = nativeHomebrewRunTestSuite()
        AlertDialog.Builder(this)
            .setTitle("Homebrew Testing Suite")
            .setMessage(report)
            .setNeutralButton("Copy") { _, _ -> copyToClipboard("Homebrew Test Report", report) }
            .setPositiveButton("Close", null)
            .show()
    }

    private fun openDebugConsoleDialog() {
        val filterInput = EditText(this).apply {
            hint = "Filter logs (e.g. ELF, ERROR, GPU, RUNTIME)..."
            setTextColor(colorTextPrimary)
            setHintTextColor(colorTextDim)
        }
        val logView = TextView(this).apply {
            typeface = Typeface.MONOSPACE
            textSize = 10.5f
            setTextColor(colorTextPrimary)
            setBackgroundColor(colorBgEditor)
            setPadding(dp(10), dp(8), dp(10), dp(8))
            text = nativeHomebrewGetDebugLog("").ifEmpty { "(no logs yet)" }
        }
        val btnRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        btnRow.addView(Button(this).apply {
            text = "Apply Filter"
            setOnClickListener {
                logView.text = nativeHomebrewGetDebugLog(filterInput.text.toString()).ifEmpty { "(no matching logs)" }
            }
        })
        btnRow.addView(Button(this).apply {
            text = "Copy"
            setOnClickListener { copyToClipboard("PS2SDK Debug Console", logView.text.toString()) }
        })
        btnRow.addView(Button(this).apply {
            text = "Clear"
            setOnClickListener {
                nativeHomebrewClearLog()
                logView.text = "(cleared)"
            }
        })
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(colorBgPanel)
            addView(filterInput)
            addView(btnRow)
            addView(ScrollView(this@MainActivity).apply { addView(logView) },
                LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(260)))
        }
        AlertDialog.Builder(this)
            .setTitle("Debug Console")
            .setView(root)
            .setPositiveButton("Close", null)
            .show()
    }

    private fun openPerfMonitorDialog() {
        val report = nativeHomebrewGetPerfReport()
        AlertDialog.Builder(this)
            .setTitle("Real Performance Monitor")
            .setMessage(report)
            .setNeutralButton("Copy") { _, _ -> copyToClipboard("PS2SDK Perf Report", report) }
            .setPositiveButton("Close", null)
            .show()
    }
}
