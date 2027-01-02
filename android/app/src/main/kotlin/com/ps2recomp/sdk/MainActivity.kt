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
import android.text.Spanned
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
import java.io.BufferedInputStream
import java.io.BufferedOutputStream
import java.util.zip.ZipEntry
import java.util.zip.ZipInputStream
import java.util.zip.ZipOutputStream

/**
 * PS2 ELF Recomp SDK — Windows Dark Monochrome IDE UI (v0.19.36).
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
    private external fun nativeHomebrewOpenDisc(path: String): Boolean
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
    private var pendingProjectTitle: String = ""
    private var pendingProjectBootElfName: String = ""
    private var pendingProjectSlug: String = ""
    private var lastTranslatedCount: String = ""
    private var lastTrapCount: String = "0"
    private var sdkVer: String = "0.19.36"
    private var currentFilter: String = ""

    // ── Theme State (persisted: Midnight Navy dark vs Soft Slate light) ──────
    private var isSoftLightTheme: Boolean = false

    // ── PS2 Midnight Navy + Soft Slate Light Theme Palette ───────────────────
    private var colorBgEditor = Color.parseColor("#0D1321")
    private var colorBgPanel = Color.parseColor("#131B2E")
    private var colorBgControl = Color.parseColor("#1A2540")
    private var colorBgPrimaryBtn = Color.parseColor("#1D4ED8")
    private var colorBgStatus = Color.parseColor("#090E1A")
    private var colorBorder = Color.parseColor("#24324D")
    private var colorBorderStrong = Color.parseColor("#33466B")
    private var colorBorderPrimaryBtn = Color.parseColor("#3B82F6")
    private var colorTabIndicator = Color.parseColor("#3B82F6")
    private var colorTextPrimary = Color.parseColor("#E2E8F0")
    private var colorTextBright = Color.parseColor("#F8FAFC")
    private var colorTextSecondary = Color.parseColor("#94A3B8")
    private var colorTextDim = Color.parseColor("#64748B")
    private var colorLineNum = Color.parseColor("#475569")
    private var colorCodeDefault = Color.parseColor("#CBD5E1")

    // Semantic status accents (for badges, logs, popups & boot states)
    private var accentBlue = Color.parseColor("#3B82F6")
    private var accentCyan = Color.parseColor("#38BDF8")
    private var accentEmerald = Color.parseColor("#22C55E")
    private var accentAmber = Color.parseColor("#F59E0B")
    private var accentCoral = Color.parseColor("#EF4444")
    private var accentViolet = Color.parseColor("#A78BFA")

    // ── Syntax Highlighting Palette ──────────────────────────────────────────
    private var synComment = Color.parseColor("#2DD4BF")
    private var synKeyword = Color.parseColor("#C084FC")
    private var synMnemonic = Color.parseColor("#A78BFA")
    private var synType = Color.parseColor("#38BDF8")
    private var synFunction = Color.parseColor("#60A5FA")
    private var synString = Color.parseColor("#22C55E")
    private var synNumber = Color.parseColor("#FBBF24")
    private var synAddress = Color.parseColor("#8E8E8E")

    private fun applyThemePalette(softLight: Boolean) {
        isSoftLightTheme = softLight
        if (softLight) {
            // Soft Slate Light — muted cool-grey surfaces, zero harsh white glare
            colorBgEditor = Color.parseColor("#DCE3EC")
            colorBgPanel = Color.parseColor("#CFD8E4")
            colorBgControl = Color.parseColor("#C2CDD9")
            colorBgPrimaryBtn = Color.parseColor("#2563EB")
            colorBgStatus = Color.parseColor("#C7D2E0")
            colorBorder = Color.parseColor("#AEBCCE")
            colorBorderStrong = Color.parseColor("#94A6BC")
            colorBorderPrimaryBtn = Color.parseColor("#1D4ED8")
            colorTabIndicator = Color.parseColor("#2563EB")
            colorTextPrimary = Color.parseColor("#1E293B")
            colorTextBright = Color.parseColor("#0F172A")
            colorTextSecondary = Color.parseColor("#475569")
            colorTextDim = Color.parseColor("#5B6B82")
            colorLineNum = Color.parseColor("#64748B")
            colorCodeDefault = Color.parseColor("#1E293B")
            accentBlue = Color.parseColor("#1D4ED8")
            accentCyan = Color.parseColor("#0369A1")
            accentEmerald = Color.parseColor("#15803D")
            accentAmber = Color.parseColor("#B45309")
            accentCoral = Color.parseColor("#B91C1C")
            accentViolet = Color.parseColor("#6D28D9")
            synComment = Color.parseColor("#0F766E")
            synKeyword = Color.parseColor("#7E22CE")
            synMnemonic = Color.parseColor("#6D28D9")
            synType = Color.parseColor("#0369A1")
            synFunction = Color.parseColor("#1D4ED8")
            synString = Color.parseColor("#15803D")
            synNumber = Color.parseColor("#B45309")
            synAddress = Color.parseColor("#64748B")
        } else {
            // PS2 Midnight Navy + One Dark Pro
            colorBgEditor = Color.parseColor("#0D1321")
            colorBgPanel = Color.parseColor("#131B2E")
            colorBgControl = Color.parseColor("#1A2540")
            colorBgPrimaryBtn = Color.parseColor("#1D4ED8")
            colorBgStatus = Color.parseColor("#090E1A")
            colorBorder = Color.parseColor("#24324D")
            colorBorderStrong = Color.parseColor("#33466B")
            colorBorderPrimaryBtn = Color.parseColor("#3B82F6")
            colorTabIndicator = Color.parseColor("#3B82F6")
            colorTextPrimary = Color.parseColor("#E2E8F0")
            colorTextBright = Color.parseColor("#F8FAFC")
            colorTextSecondary = Color.parseColor("#94A3B8")
            colorTextDim = Color.parseColor("#64748B")
            colorLineNum = Color.parseColor("#475569")
            colorCodeDefault = Color.parseColor("#CBD5E1")
            accentBlue = Color.parseColor("#3B82F6")
            accentCyan = Color.parseColor("#38BDF8")
            accentEmerald = Color.parseColor("#22C55E")
            accentAmber = Color.parseColor("#F59E0B")
            accentCoral = Color.parseColor("#EF4444")
            accentViolet = Color.parseColor("#A78BFA")
            synComment = Color.parseColor("#2DD4BF")
            synKeyword = Color.parseColor("#C084FC")
            synMnemonic = Color.parseColor("#A78BFA")
            synType = Color.parseColor("#38BDF8")
            synFunction = Color.parseColor("#60A5FA")
            synString = Color.parseColor("#22C55E")
            synNumber = Color.parseColor("#FBBF24")
            synAddress = Color.parseColor("#8E8E8E")
        }
    }

    private fun toggleTheme() {
        val next = !isSoftLightTheme
        getSharedPreferences("ps2sdk_prefs", MODE_PRIVATE)
            .edit()
            .putBoolean("soft_light_theme", next)
            .apply()
        recreate()
    }

    private val regRegex = Regex("\\$[a-z0-9]+")
    private val hexNumRegex = Regex("(?<![A-Za-z_])(?:-?0x[0-9a-fA-F]+|-?\\d+)(?![A-Za-z0-9_])")
    private val strRegex = Regex("\"[^\"]*\"")
    private val cppKeywordRegex = Regex("\\b(?:namespace|void|if|else|return|for|while|switch|case|break|continue|const|constexpr|static|auto|struct|class|using|typename|true|false|nullptr)\\b")
    private val cppTypeRegex = Regex("\\b(?:EeRuntime|uint8_t|uint16_t|uint32_t|uint64_t|int8_t|int16_t|int32_t|int64_t|size_t|float|double|bool|char|int)\\b")
    private val cppFuncRegex = Regex("\\b(?:region_[0-9a-fA-F]+|sub_[0-9a-fA-F]+)\\b")

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val prefs = getSharedPreferences("ps2sdk_prefs", MODE_PRIVATE)
        applyThemePalette(prefs.getBoolean("soft_light_theme", false))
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
        // gpuBadgeView moved to bottom status bar (v0.9.30)
        root.addView(titleBar)

        // ── 2. Desktop Menu Strip (real PopupMenus) ──────────────────────────
        val menuStrip = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundColor(colorBgEditor)
            setPadding(dp(8), dp(0), dp(8), dp(4))
        }
        menuStrip.addView(makeMenuAnchor("File") { showFileMenu(it) })
        menuStrip.addView(makeMenuAnchor("View") { showViewMenu(it) })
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
        val makeCluster = {
            LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                gravity = Gravity.CENTER_VERTICAL
                background = flatBox(colorBgEditor, colorBorder, dp(5))
                setPadding(dp(3), dp(3), dp(3), dp(3))
            }
        }
        val makeTbSep = {
            View(this).apply {
                setBackgroundColor(colorBorderStrong)
                layoutParams = LinearLayout.LayoutParams(dp(1), dp(20)).apply {
                    marginStart = dp(7)
                    marginEnd = dp(7)
                }
            }
        }
        val makeChip = { label: String, textColor: Int, bgColor: Int, borderColor: Int, onClick: (() -> Unit)? ->
            TextView(this).apply {
                text = label
                setTextColor(textColor)
                textSize = 10f
                typeface = Typeface.create(Typeface.MONOSPACE, Typeface.BOLD)
                maxLines = 1
                background = flatBox(bgColor, borderColor, dp(4))
                setPadding(dp(8), dp(4), dp(8), dp(4))
                if (onClick != null) {
                    isClickable = true
                    isFocusable = true
                    setOnClickListener { onClick() }
                }
            }
        }

        val actionRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }

        // Cluster 1: File / I/O
        val ioCluster = makeCluster().apply {
            addView(makeToolbarButton("Open ISO/ELF", colorBgControl, colorBorderStrong, colorTextPrimary) { openFilePicker() })
            addView(spacer(dp(4)))
            addView(makeToolbarButton("Extract BOOT2", colorBgControl, colorBorderStrong, colorTextPrimary) { extractBootElfFromSelectedIso() })
            addView(spacer(dp(4)))
            addView(makeToolbarButton("Export .cpp", colorBgPrimaryBtn, colorBorderPrimaryBtn, Color.parseColor("#F8FAFC")) { exportCpp() })
        }
        actionRow.addView(ioCluster)
        actionRow.addView(makeTbSep())

        // Cluster 2: Essential Preview & Lab shortcuts (Reset/controls live inside Lab/Preview)
        val runCluster = makeCluster().apply {
            addView(makeToolbarButton("Preview", colorBgControl, accentBlue, accentBlue) { openGamePreviewDialog() })
            addView(spacer(dp(4)))
            addView(makeToolbarButton("Lab", colorBgControl, colorBorderStrong, colorTextPrimary) { openHomebrewLabDialog() })
        }
        actionRow.addView(runCluster)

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
        toolbar.addView(spacer(dp(6)))
        toolbar.addView(makeChip(
            if (isSoftLightTheme) "☀ Soft" else "☾ Navy",
            if (isSoftLightTheme) accentAmber else accentCyan,
            colorBgEditor,
            colorBorderStrong
        ) { toggleTheme() })
        root.addView(toolbar)
        root.addView(View(this).apply {
            setBackgroundColor(accentBlue)
            alpha = 0.55f
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(1))
        })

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
            text = "Developer Engine : ReyForge"
            setTextColor(accentCyan)
            textSize = 10.2f
            typeface = Typeface.create(Typeface.MONOSPACE, Typeface.BOLD)
            setPadding(0, dp(2), 0, dp(2))
        })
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
            background = flatBox(Color.parseColor("#0A0F1C"), colorBorderStrong, dp(4))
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
        gpuBadgeView = TextView(this).apply {
            text = "ARM64 • Vulkan"
            setTextColor(accentEmerald)
            textSize = 10f
            typeface = Typeface.MONOSPACE
            maxLines = 1
            background = flatBox(colorBgEditor, colorBorder, dp(3))
            setPadding(dp(7), dp(2), dp(7), dp(2))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { marginEnd = dp(8) }
        }
        footer.addView(gpuBadgeView)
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
            menu.add(0, 3, 2, "Export Android Native Port (.zip)...")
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

    private fun showViewMenu(anchor: View) {
        PopupMenu(this, anchor).apply {
            menu.add(0, 1, 0, if (isSoftLightTheme) "● Tema: Soft Slate (Terang Lembut)" else "Tema: Soft Slate (Terang Lembut)")
            menu.add(0, 2, 1, if (!isSoftLightTheme) "● Tema: Midnight Navy (Gelap)" else "Tema: Midnight Navy (Gelap)")
            setOnMenuItemClickListener { item ->
                val targetLight = item.itemId == 1
                if (targetLight != isSoftLightTheme) {
                    toggleTheme()
                }
                true
            }
            show()
        }
    }

    private fun showHelpMenu(anchor: View) {
        PopupMenu(this, anchor).apply {
            menu.add(0, 1, 0, "About PS2 ELF Recomp SDK")
            setOnMenuItemClickListener {
                val body = TextView(this@MainActivity).apply {
                    text = colorizeConsoleText(
                        "Developer Engine : ReyForge\n" +
                            "Static recompilation SDK & ARM64 workbench.\n\n" +
                            "• Reads local user-owned ISO/BIN/ELF32\n" +
                            "• Zero-copy ISO9660 BOOT2 extraction\n" +
                            "• R5900 / MMI / COP1 / VU0 decode & C++20 export\n" +
                            "• Honest unsupported instruction reporting (no silent NOPs)\n\n" +
                            "Target: arm64-v8a (Android 10 / Samsung DeX)"
                    )
                    setTextColor(colorTextPrimary)
                    textSize = 11.5f
                    typeface = Typeface.MONOSPACE
                    setPadding(dp(12), dp(10), dp(12), dp(10))
                }
                showStyledDialog(
                    title = "PS2 ELF Recomp SDK v$sdkVer",
                    badge = "REYFORGE",
                    badgeColor = accentCyan,
                    body = body
                )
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
            runOnUiThread { gpuBadgeView.text = "● $badge" }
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

    private data class ProjectZipStats(
        val regionFunctions: Int,
        val filesWritten: Int,
        val uncompressedBytes: Long
    )

    private data class GeneratedRegion(val name: String, val body: String)

    private fun exportProjectZip() {
        val inputPath = selectedFilePath
        val title = selectedGameTitle.ifBlank { "PS2 Native Port" }
        val selectedElfName = selectedBootElfName
        showSingleLoading(
            "Export Android Native Port",
            "Translating the selected ELF and preparing a self-contained ARM64 project..."
        )
        worker.execute {
            try {
                var elfPath = inputPath
                var bootElfName = selectedElfName

                // ISO/BIN inputs are supported directly: extract SYSTEM.CNF's BOOT2 ELF first.
                // An empty path keeps the built-in clean-room demo export available.
                if (inputPath.isNotBlank() && selectedElfName.isBlank()) {
                    val extractedElf = File(cacheDir, "native_port_boot2.elf")
                    val extraction = nativeExtractBootElf(inputPath, extractedElf.absolutePath)
                    if (extraction.startsWith("Error:") || !extractedElf.isFile || extractedElf.length() == 0L) {
                        runOnUiThread {
                            showSingleMessage(
                                "Native Port Export Error",
                                "Could not extract BOOT2 from the selected ISO/BIN.\n$extraction"
                            )
                        }
                        return@execute
                    }
                    val parts = extraction.split("|", limit = 2)
                    elfPath = extractedElf.absolutePath
                    bootElfName = parts.getOrNull(1)?.trim().orEmpty().ifBlank { "BOOT2.ELF" }
                }

                val generated = nativeExportCpp(elfPath)
                if (generated.startsWith("Error:")) {
                    runOnUiThread { showSingleMessage("Native Port Export Error", generated) }
                    return@execute
                }

                val report = nativeInspectTab(elfPath, 3)
                if (report.startsWith("ELF Error:") || report.startsWith("Error:")) {
                    runOnUiThread { showSingleMessage("Analysis Report Error", report) }
                    return@execute
                }

                pendingProjectCpp = generated
                pendingProjectTitle = title
                pendingProjectBootElfName = bootElfName.ifBlank { "demo_cleanroom.elf" }
                pendingProjectSlug = title.lowercase()
                    .replace(Regex("[^a-z0-9]+"), "_")
                    .trim('_')
                    .ifEmpty { "ps2_native_port" }
                lastTrapsReport = report

                runOnUiThread {
                    updateTrapsFromReport(report)
                    val intent = Intent(Intent.ACTION_CREATE_DOCUMENT).apply {
                        addCategory(Intent.CATEGORY_OPENABLE)
                        type = "application/zip"
                        putExtra(Intent.EXTRA_TITLE, "${pendingProjectSlug}_android_native_v${sdkVer}.zip")
                    }
                    @Suppress("DEPRECATION")
                    startActivityForResult(intent, REQ_SAVE_PROJECT_ZIP)
                }
            } catch (e: Exception) {
                runOnUiThread {
                    showSingleMessage("Native Port Export Error", e.message ?: "Unknown export error")
                }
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

    private fun cppString(value: String): String = buildString {
        append('"')
        value.forEach { ch ->
            when (ch) {
                '\\' -> append("\\\\")
                '"' -> append("\\\"")
                '\n' -> append("\\n")
                '\r' -> append("\\r")
                '\t' -> append("\\t")
                else -> append(ch)
            }
        }
        append('"')
    }

    private fun jsonString(value: String): String = buildString {
        append('"')
        value.forEach { ch ->
            when (ch) {
                '\\' -> append("\\\\")
                '"' -> append("\\\"")
                '\n' -> append("\\n")
                '\r' -> append("\\r")
                '\t' -> append("\\t")
                else -> if (ch.code < 0x20) append("\\u%04x".format(ch.code)) else append(ch)
            }
        }
        append('"')
    }

    private fun extractGeneratedRegions(cppSource: String): List<GeneratedRegion> {
        // Current recompiler output emits one callable function per guest entry
        // using [[maybe_unused]] on the EeRuntime parameter. Older exports used
        // region_* wrappers; accept both forms for backward compatibility.
        val pattern = Regex(
            "(?m)^void\\s+(?!RegisterGeneratedFunctions\\b)([A-Za-z_][A-Za-z0-9_]*)\\s*\\(\\s*(?:\\[\\[maybe_unused\\]\\]\\s*)?ps2sdk::ee::EeRuntime&\\s+ee\\s*\\)\\s*\\{"
        )
        val matches = pattern.findAll(cppSource).toList()
        if (matches.isEmpty()) {
            throw IllegalStateException("The recompiler output contains no callable guest functions; ZIP export was stopped.")
        }
        val namespaceEnd = Regex("(?m)^}\\s*//\\s*namespace ps2_game\\s*$")
            .findAll(cppSource).lastOrNull()?.range?.first ?: cppSource.length
        val registryStart = Regex("(?m)^inline void RegisterGeneratedFunctions\\s*\\(")
            .find(cppSource)?.range?.first ?: namespaceEnd
        return matches.mapIndexed { index, match ->
            val nextFunction = if (index + 1 < matches.size) matches[index + 1].range.first else namespaceEnd
            val end = minOf(nextFunction, registryStart, namespaceEnd)
            val body = cppSource.substring(match.range.first, end).trim()
            if (!body.endsWith("}")) {
                throw IllegalStateException("Generated guest function ${match.groupValues[1]} has an incomplete body.")
            }
            GeneratedRegion(match.groupValues[1], body)
        }
    }

    private fun extractGeneratedRegistry(cppSource: String): String {
        val registrations = Regex(
            "(?m)^\\s*ee\\.RegisterFunction\\((0x[0-9a-fA-F]+),\\s*([A-Za-z_][A-Za-z0-9_]*)\\);\\s*$"
        ).findAll(cppSource).toList()
        if (registrations.isEmpty()) {
            throw IllegalStateException("The generated source has no EeRuntime function registration table; ZIP export was stopped.")
        }
        return buildString {
            append("#include \"ps2sdk/ee/ee_runtime.hpp\"\n")
            append("#include \"regions.hpp\"\n\n")
            append("namespace ps2_game {\n")
            append("void RegisterGeneratedFunctions(ps2sdk::ee::EeRuntime& ee) {\n")
            registrations.forEach { match ->
                append("  ee.RegisterFunction(${match.groupValues[1]}, ${match.groupValues[2]});\n")
            }
            append("}\n}  // namespace ps2_game\n")
        }
    }

    private fun writeProjectZip(uri: Uri, cppSource: String, trapsReport: String): ProjectZipStats {
        val slug = pendingProjectSlug.ifBlank { makeProjectSlug() }
        val title = pendingProjectTitle.ifBlank { selectedGameTitle.ifBlank { slug } }
        val elfName = pendingProjectBootElfName.ifBlank { selectedBootElfName.ifBlank { "demo_cleanroom.elf" } }
        val regions = extractGeneratedRegions(cppSource)
        val generatedRegistry = extractGeneratedRegistry(cppSource)
        val translated = Regex("Translated:\\s*(\\d+)").find(trapsReport)?.groupValues?.get(1)?.toLongOrNull() ?: 0L
        val unsupported = Regex("Unsupported:\\s*(\\d+)").find(trapsReport)?.groupValues?.get(1)?.toLongOrNull() ?: 0L
        val gameId = slug.uppercase().replace(Regex("[^A-Z0-9_]+"), "_").trim('_').ifBlank { "PS2_GAME" }

        var filesWritten = 0
        var totalBytes = 0L
        val rawOut = contentResolver.openOutputStream(uri)
            ?: throw IllegalStateException("The selected destination did not provide an output stream.")

        rawOut.use { stream ->
            ZipOutputStream(BufferedOutputStream(stream)).use { zos ->
                fun putBytes(path: String, data: ByteArray) {
                    zos.putNextEntry(ZipEntry(path))
                    zos.write(data)
                    zos.closeEntry()
                    filesWritten++
                    totalBytes += data.size
                }

                fun putText(path: String, content: String) = putBytes(path, content.toByteArray(Charsets.UTF_8))

                // Copy the complete, self-contained Android/NDK template bundled with the SDK.
                ZipInputStream(BufferedInputStream(assets.open("native_port_template.zip"))).use { input ->
                    var entry = input.nextEntry
                    val buffer = ByteArray(64 * 1024)
                    while (entry != null) {
                        if (!entry.isDirectory) {
                            zos.putNextEntry(ZipEntry(entry.name))
                            while (true) {
                                val count = input.read(buffer)
                                if (count <= 0) break
                                zos.write(buffer, 0, count)
                                totalBytes += count
                            }
                            zos.closeEntry()
                            filesWritten++
                        }
                        input.closeEntry()
                        entry = input.nextEntry
                    }
                }

                // Keep each generated region function intact in its own translation unit.
                val declarations = buildString {
                    append("#pragma once\n\n")
                    append("#include \"ps2sdk/ee/ee_runtime.hpp\"\n\n")
                    append("namespace ps2_game {\n")
                    regions.forEach { append("void ${it.name}(ps2sdk::ee::EeRuntime& ee);\n") }
                    append("void RegisterGeneratedFunctions(ps2sdk::ee::EeRuntime& ee);\n")
                    append("}  // namespace ps2_game\n")
                }
                putText("app/src/main/cpp/generated/include/regions.hpp", declarations)
                putText("app/src/main/cpp/generated/registry.cpp", generatedRegistry)

                val configHeader = buildString {
                    append("#pragma once\n#include <cstddef>\n#include <cstdint>\n\n")
                    append("namespace ps2_game::config {\n")
                    append("inline constexpr const char* kGameId = ${cppString(gameId)};\n")
                    append("inline constexpr const char* kGameTitle = ${cppString(title)};\n")
                    append("inline constexpr const char* kBootElfName = ${cppString(elfName)};\n")
                    append("inline constexpr std::size_t kRegionFunctionCount = ${regions.size}u;\n")
                    append("inline constexpr std::uint64_t kTranslatedInstructions = ${translated}ull;\n")
                    append("inline constexpr std::uint64_t kUnsupportedInstructions = ${unsupported}ull;\n")
                    append("}  // namespace ps2_game::config\n")
                }
                putText("app/src/main/cpp/generated/include/game_config.hpp", configHeader)

                regions.forEachIndexed { index, region ->
                    val source = buildString {
                        append("// Static recompilation output generated by PS2 ELF Recomp SDK v$sdkVer\n")
                        append("// Region function: ${region.name}\n")
                        append("#include \"ps2sdk/ee/ee_runtime.hpp\"\n")
                        append("#include <cmath>\n\n")
                        append("namespace ps2_game {\n")
                        append(region.body)
                        append("\n}  // namespace ps2_game\n")
                    }
                    putText("app/src/main/cpp/generated/regions/region_%04d.cpp".format(index + 1), source)
                }

                val toml = buildString {
                    append("[game]\n")
                    append("id = \"$gameId\"\n")
                    append("title = \"${title.replace("\\", "\\\\").replace("\"", "\\\"")}\"\n")
                    append("region = \"UNKNOWN\"\n\n")
                    append("[elf]\npath = \"assets/boot.elf\"\nentry_point = \"0x00000000\"\n\n")
                    append("[recompiler]\nexecution_mode = \"native\"\nstrict_unsupported_traps = true\n\n")
                    append("[runtime]\ntarget_abi = \"arm64-v8a\"\ngraphics_api = \"vulkan\"\n")
                    append("\n# This profile records export metadata; it does not imply full PS2 compatibility.\n")
                }
                putText("config/game.toml", toml)
                putText("reports/traps_report.txt", trapsReport)

                val metadata = buildString {
                    append("{\n")
                    append("  \"sdk_version\": ${jsonString(sdkVer)},\n")
                    append("  \"project_slug\": ${jsonString(slug)},\n")
                    append("  \"game_title\": ${jsonString(title)},\n")
                    append("  \"boot_elf_name\": ${jsonString(elfName)},\n")
                    append("  \"target_abi\": \"arm64-v8a\",\n")
                    append("  \"region_functions\": ${regions.size},\n")
                    append("  \"translated_instructions\": $translated,\n")
                    append("  \"unsupported_instruction_markers\": $unsupported,\n")
                    append("  \"native_project_build_scaffold\": true,\n")
                    append("  \"gameplay_verified\": false,\n")
                    append("  \"commercial_game_assets_embedded\": false\n")
                    append("}\n")
                }
                putText("reports/project.json", metadata)

                val readme = """# ${title} — Android Native Recompilation Project

Generated by PS2 ELF Recomp SDK v$sdkVer.

## Included

- Generated C++ region functions: ${regions.size}
- Translated instruction count reported by analyzer: $translated
- Unsupported instruction markers: $unsupported
- Self-contained C++ runtime source subset and Android NDK/CMake project
- GitHub Actions workflow to build an `arm64-v8a` debug APK
- Analysis report: `reports/traps_report.txt`

## Build on GitHub

1. Create a new GitHub repository and push the contents of this archive to its root.
2. Open the **Actions** tab and run the `Build generated Android native port` workflow, or push to `main` / `master`.
3. Download the `native-port-arm64-debug-apk` artifact.

Local build (JDK 17, Android SDK, NDK 26.3.11579264, CMake 3.22.1, Gradle 8.7):

```bash
gradle :app:assembleDebug --no-daemon
```

## Important compatibility status

This archive is a self-contained **native Android build scaffold** containing generated C++ and the SDK runtime source subset. It is not yet a verified playable HMSTH/PS2 port. Generated functions still depend on the current `EeRuntime` semantic helpers; `DispatchCall` may fall back to the interpreter, and unsupported instruction markers remain. Complete EE/IOP services, IRX loading and module ABI, CDVD asset access, VU microprogram execution, GS rendering, SPU2 audio, native function dispatch, and the Android game loop before claiming gameplay compatibility.

No commercial disc image, BOOT ELF binary, BIOS, or extracted game assets are embedded. Use assets legally obtained from your own disc and add the required runtime extraction/loading code before gameplay testing.

## Source layout

- `app/src/main/cpp/generated/` — translated region C++ and game metadata headers
- `app/src/main/cpp/ps2sdk_runtime/` — bundled runtime/compiler support sources from the MIT-licensed SDK
- `app/src/main/cpp/CMakeLists.txt` — Android NDK and host smoke-build configuration
- `config/game.toml` — per-game profile
- `reports/` — unsupported instruction and project metadata reports
"""
                putText("README.md", readme)

                val status = """# Porting Status — ${title}

| Gate | Export status |
|---|---|
| ELF32 analysis | Performed by the SDK exporter |
| Static C++ source generation | Generated for ${regions.size} region function(s) |
| Native ARM64 build project | Included; compile must be verified in GitHub Actions |
| Direct ARM64 instruction lowering | Not complete; generated C++ calls runtime semantic helpers |
| Complete IOP/IRX and LOADFILE | Not complete for all game dependencies |
| Complete VU0/VU1 microprogram execution | Not complete |
| Complete GS/Vulkan renderer | Not verified |
| SPU2 Android audio output | Not verified |
| Game assets and disc runtime | Not embedded; must be integrated from user's own media |
| Retail-game boot/gameplay | Not verified |

Unsupported instructions reported: $unsupported. Do not replace these with NOPs. Implement semantics or add verified game-specific handling, then rerun analysis and tests.
"""
                putText("PORTING_STATUS.md", status)
            }
        }
        return ProjectZipStats(regions.size, filesWritten, totalBytes)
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
            showSingleLoading("Writing Android Native ZIP", "Packing generated C++, runtime sources, Gradle project, CMake and reports...")
            worker.execute {
                try {
                    val result = writeProjectZip(uri, cpp, report)
                    runOnUiThread {
                        showSingleMessage(
                            "Android Native Port ZIP Exported",
                            "Saved self-contained Android/NDK project (${formatSize(result.uncompressedBytes)} uncompressed).\n" +
                                "• Generated region functions: ${result.regionFunctions}\n" +
                                "• Files written: ${result.filesWritten}\n" +
                                "• Includes runtime sources, CMake, Gradle app, GitHub Actions workflow, and reports.\n\n" +
                                "Important: the native project scaffold is generated, but playable PS2 game compatibility is not yet verified. Review PORTING_STATUS.md."
                        )
                        updateStatusBar("Exported Android native ZIP")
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

    // ── Homebrew Lab & Game Preview (v0.9.30) ─────────────────────────────────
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

    // ── Styled Midnight Navy Popup Builder & Colorizer (v0.9.30) ───────────────
    private fun colorizeConsoleText(raw: String): CharSequence {
        val sb = SpannableStringBuilder()
        raw.lines().forEachIndexed { idx, line ->
            val start = sb.length
            sb.append(line)
            val end = sb.length
            val col = when {
                line.contains("[FAIL]") || line.contains("[ERROR]") || line.startsWith("ERROR") || line.contains("Last Error:") -> accentCoral
                line.contains("[PASS]") || line.contains("ALL ") || line.startsWith("State: RUNNING") || line.contains("Can Run:              YES") -> accentEmerald
                line.contains("Hotspot PC:") || line.contains("Stall Hint:") || line.contains("[TEST]") || line.contains("[DEBUG]") -> accentAmber
                line.contains("[GPU]") || line.contains("[MMIO]") || line.contains("MMIO Writes") || line.contains("Current PC:") -> accentCyan
                line.contains("[ELF]") || line.contains("[SIF]") || line.contains("EE Syscalls") || line.contains("Recent Syscalls") -> accentBlue
                line.startsWith("===") -> accentViolet
                else -> colorTextPrimary
            }
            if (end > start) {
                sb.setSpan(ForegroundColorSpan(col), start, end, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE)
            }
            if (idx < raw.lines().size - 1) sb.append('\n')
        }
        return sb
    }

    private fun makeDialogBtn(
        label: String,
        bgColor: Int = colorBgControl,
        borderColor: Int = colorBorderStrong,
        textColor: Int = colorTextPrimary,
        onClick: () -> Unit
    ): TextView {
        return TextView(this).apply {
            text = label
            textSize = 11f
            typeface = Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD)
            setTextColor(textColor)
            gravity = Gravity.CENTER
            setPadding(dp(12), dp(6), dp(12), dp(6))
            background = flatBox(bgColor, borderColor, dp(4))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { rightMargin = dp(6) }
            isClickable = true
            isFocusable = true
            setOnClickListener { onClick() }
        }
    }

    private fun showStyledDialog(
        title: String,
        badge: String,
        badgeColor: Int,
        body: View,
        onCopy: (() -> Unit)? = null,
        onDismiss: (() -> Unit)? = null,
        wide: Boolean = false
    ): AlertDialog {
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setBackgroundColor(colorBgStatus)
            setPadding(dp(14), dp(10), dp(14), dp(10))
            addView(View(this@MainActivity).apply {
                background = flatBox(badgeColor, badgeColor, dp(2))
                layoutParams = LinearLayout.LayoutParams(dp(4), dp(16)).apply { rightMargin = dp(10) }
            })
            addView(TextView(this@MainActivity).apply {
                text = title
                textSize = 13.5f
                typeface = Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD)
                setTextColor(colorTextBright)
                layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
            })
            addView(TextView(this@MainActivity).apply {
                text = badge
                textSize = 9.5f
                typeface = Typeface.MONOSPACE
                setTextColor(badgeColor)
                setPadding(dp(7), dp(2), dp(7), dp(2))
                background = flatBox(colorBgEditor, badgeColor, dp(3))
            })
        }

        val divider = View(this).apply {
            setBackgroundColor(colorBorder)
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(1))
        }
        val footerDivider = View(this).apply {
            setBackgroundColor(colorBorder)
            layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(1))
        }

        var dlg: AlertDialog? = null
        val footer = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.END or Gravity.CENTER_VERTICAL
            setBackgroundColor(colorBgStatus)
            setPadding(dp(12), dp(8), dp(12), dp(8))
            if (onCopy != null) {
                addView(makeDialogBtn("Copy", colorBgControl, accentCyan, accentCyan) { onCopy() })
            }
            addView(makeDialogBtn("Close", colorBgControl, colorBorderStrong, colorTextBright) { dlg?.dismiss() })
        }

        val card = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = flatBox(colorBgPanel, colorBorderStrong, dp(6))
            addView(header)
            addView(divider)
            if (wide) {
                addView(body, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f))
            } else {
                addView(body)
            }
            addView(footerDivider)
            addView(footer)
        }

        val created = AlertDialog.Builder(this)
            .setView(card)
            .create()
        created.window?.setBackgroundDrawable(android.graphics.drawable.ColorDrawable(Color.TRANSPARENT))
        if (onDismiss != null) {
            created.setOnDismissListener { onDismiss() }
        }
        dlg = created
        created.show()
        if (wide) {
            val dm = resources.displayMetrics
            created.window?.setLayout(
                (dm.widthPixels * 0.94f).toInt(),
                (dm.heightPixels * 0.90f).toInt()
            )
        }
        return created
    }

    private fun openHomebrewLabDialog() {
        val statusText = TextView(this).apply {
            text = colorizeConsoleText(nativeHomebrewGetStatus())
            typeface = Typeface.MONOSPACE
            textSize = 11f
            setBackgroundColor(colorBgEditor)
            setPadding(dp(12), dp(10), dp(12), dp(10))
            setLineSpacing(dp(2).toFloat(), 1.05f)
        }
        val scroll = ScrollView(this).apply {
            background = flatBox(colorBgEditor, colorBorder, dp(4))
            addView(statusText)
        }
        val btnRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(dp(0), dp(0), dp(0), dp(10))
        }
        lateinit var runBtn: TextView
        fun refreshRunState() {
            val canRun = nativeHomebrewCanRun()
            runBtn.isEnabled = canRun
            runBtn.alpha = if (canRun) 1f else 0.45f
        }
        val loadBtn = makeDialogBtn("Load ELF / ISO / BIN", colorBgControl, accentBlue, colorTextBright) {
            if (selectedFilePath.isEmpty()) {
                statusText.text = colorizeConsoleText("ERROR: Open an ELF or ISO/BIN first from the top toolbar.")
            } else {
                statusText.text = colorizeConsoleText(nativeHomebrewLoadElf(selectedFilePath))
                refreshRunState()
            }
        }
        val demoBtn = makeDialogBtn("Demo ELF", colorBgControl, accentViolet, accentViolet) {
            statusText.text = colorizeConsoleText(nativeHomebrewLoadDemoElf())
            refreshRunState()
        }
        runBtn = makeDialogBtn("Run Game", colorBgPrimaryBtn, borderColor = colorBorderPrimaryBtn, textColor = Color.parseColor("#F8FAFC")) {
            if (nativeHomebrewStart()) {
                homelabRunning = true
                homelabUserPaused = false
                Thread {
                    nativeHomebrewStepFrame(100000)
                    homelabPreviewHandler.post { statusText.text = colorizeConsoleText(nativeHomebrewGetStatus()) }
                }.start()
            } else {
                statusText.text = colorizeConsoleText(nativeHomebrewGetStatus())
            }
        }
        val stopBtn = makeDialogBtn("Stop", colorBgControl, accentCoral, accentCoral) {
            stopHomebrewLoop()
            nativeHomebrewStop()
            homelabRunning = false
            statusText.text = colorizeConsoleText(nativeHomebrewGetStatus())
        }
        val previewBtn = makeDialogBtn("Preview", colorBgControl, accentEmerald, accentEmerald) {
            openGamePreviewDialog()
        }
        refreshRunState()

        btnRow.addView(loadBtn)
        btnRow.addView(demoBtn)
        btnRow.addView(runBtn)
        btnRow.addView(stopBtn)
        btnRow.addView(previewBtn)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(12), dp(10), dp(12), dp(10))
            addView(btnRow)
            addView(scroll, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(250)))
        }

        showStyledDialog(
            title = "Homebrew Lab · Static Recomp Runtime",
            badge = "EE R5900",
            badgeColor = accentBlue,
            body = root,
            onCopy = { copyToClipboard("Homebrew Lab Status", nativeHomebrewGetStatus()) }
        )
    }

    private fun openGamePreviewDialog() {
        val img = ImageView(this).apply {
            setBackgroundColor(Color.parseColor("#0A0F1C"))
            scaleType = ImageView.ScaleType.FIT_CENTER
            adjustViewBounds = true
            setPadding(dp(2), dp(2), dp(2), dp(2))
            background = flatBox(Color.parseColor("#0A0F1C"), colorBorderStrong, dp(4))
        }
        val info = TextView(this).apply {
            typeface = Typeface.MONOSPACE
            textSize = 10f
            setPadding(dp(10), dp(6), dp(10), dp(6))
            background = flatBox(colorBgEditor, colorBorder, dp(4))
            setLineSpacing(dp(1).toFloat(), 1.1f)
            text = colorizeConsoleText("640x448 (4:3) • Real Runtime Output")
        }
        val previewBitmap = Bitmap.createBitmap(640, 448, Bitmap.Config.ARGB_8888)
        val renderFrame = {
            val argb = nativeHomebrewGetFramebufferArgb()
            if (argb != null && argb.size == 640 * 448) {
                previewBitmap.setPixels(argb, 0, 640, 0, 0, 640, 448)
                img.setImageBitmap(previewBitmap)
            }
            val lines = nativeHomebrewGetStatus().lines()
            val pick = listOf(
                "State:", "Current PC:", "Instructions Exec:", "Frames Executed:",
                "Measured FPS:", "Last Frame Time:", "Process RSS RAM:",
                "GS Draw Calls:", "MMIO Writes", "EE Syscalls", "Last Missed Syscall:", "Disc / IRX Modules:", "Last Disc Read:", "LOADFILE (Req/OK/Fail):", "LOADFILE Path:", "LOADFILE Error:", "SIF0 IRQ", "IOP RPC", "DMAC Handlers:", "SIF Regs:", "Last SifSetDma:", "Hotspot PC:",
                "Stall Hint:", "Hotspot Regs:", "Hotspot Args:", "Recent Syscalls", "Last Error:"
            )
            val compact = lines.filter { l -> pick.any { l.startsWith(it) } }
                .joinToString("\n") { it.replace(Regex("\\s+"), " ").trim() }
            info.text = colorizeConsoleText(compact.ifEmpty { "IDLE — Press Play or Step" })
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
        val playBtn = makeDialogBtn("▶ Play", colorBgPrimaryBtn, colorBorderPrimaryBtn, Color.parseColor("#F8FAFC")) {
            if (!homelabRunning && nativeHomebrewCanRun()) {
                nativeHomebrewStart()
                homelabRunning = true
            }
            homelabUserPaused = false
            if (homelabRunning) startAutoPlay()
            renderFrame()
        }
        val pauseBtn = makeDialogBtn("❚❚ Pause", colorBgControl, accentAmber, accentAmber) {
            homelabUserPaused = true
            workerActive.set(false)
            stopHomebrewLoop()
            nativeHomebrewPause()
            renderFrame()
        }
        val stepBtn = makeDialogBtn("▸| Step", colorBgControl, accentCyan, accentCyan) {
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
        val restartBtn = makeDialogBtn("↻ Restart", colorBgControl, colorBorderStrong, colorTextPrimary) {
            workerActive.set(false)
            stopHomebrewLoop()
            if (nativeHomebrewRestart()) {
                homelabRunning = true
                homelabUserPaused = false
                startAutoPlay()
            }
            renderFrame()
        }
        val stopBtn = makeDialogBtn("■ Stop", colorBgControl, accentCoral, accentCoral) {
            workerActive.set(false)
            stopHomebrewLoop()
            nativeHomebrewStop()
            homelabRunning = false
            renderFrame()
        }

        val btnRow1 = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { bottomMargin = dp(6) }
            addView(playBtn, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply { marginEnd = dp(4) })
            addView(pauseBtn, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply { marginStart = dp(4) })
        }
        val btnRow2 = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { bottomMargin = dp(6) }
            addView(stepBtn, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply { marginEnd = dp(4) })
            addView(restartBtn, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f).apply { marginStart = dp(4) })
        }
        stopBtn.layoutParams = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT,
            LinearLayout.LayoutParams.WRAP_CONTENT
        )

        val controlsCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = flatBox(colorBgEditor, colorBorder, dp(5))
            setPadding(dp(8), dp(8), dp(8), dp(8))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { bottomMargin = dp(8) }
            addView(TextView(this@MainActivity).apply {
                text = "Controls"
                setTextColor(colorTextSecondary)
                textSize = 10.5f
                typeface = Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD)
                setPadding(0, 0, 0, dp(6))
            })
            addView(btnRow1)
            addView(btnRow2)
            addView(stopBtn)
        }

        val logScroll = ScrollView(this).apply {
            background = flatBox(colorBgEditor, colorBorder, dp(4))
            addView(info)
        }
        val logCard = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = flatBox(colorBgControl, colorBorder, dp(5))
            setPadding(dp(8), dp(8), dp(8), dp(8))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
            )
            addView(TextView(this@MainActivity).apply {
                text = "Live Telemetry & Log"
                setTextColor(colorTextSecondary)
                textSize = 10.5f
                typeface = Typeface.create(Typeface.SANS_SERIF, Typeface.BOLD)
                setPadding(0, 0, 0, dp(6))
            })
            addView(logScroll, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f))
        }

        val sidePanel = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1f).apply {
                marginStart = dp(10)
            }
            addView(controlsCard)
            addView(logCard)
        }

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(dp(12), dp(10), dp(12), dp(10))
            addView(img, LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.MATCH_PARENT, 1.78f))
            addView(sidePanel)
        }
        renderFrame()

        showStyledDialog(
            title = "Game Preview · Real Execution Output",
            badge = "640x448 • 4:3",
            badgeColor = accentEmerald,
            body = root,
            wide = true,
            onCopy = { copyToClipboard("Game Preview Telemetry", nativeHomebrewGetStatus()) },
            onDismiss = { workerActive.set(false); stopHomebrewLoop() }
        )
    }

    private fun runHomebrewTestSuiteDialog() {
        val report = nativeHomebrewRunTestSuite()
        val view = TextView(this).apply {
            typeface = Typeface.MONOSPACE
            textSize = 10.5f
            setBackgroundColor(colorBgEditor)
            setPadding(dp(12), dp(10), dp(12), dp(10))
            setLineSpacing(dp(2).toFloat(), 1.08f)
            text = colorizeConsoleText(report)
        }
        val body = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(12), dp(10), dp(12), dp(10))
            addView(ScrollView(this@MainActivity).apply {
                background = flatBox(colorBgEditor, colorBorder, dp(4))
                addView(view)
            }, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(290)))
        }
        showStyledDialog(
            title = "Homebrew Testing Suite",
            badge = "SELFTEST",
            badgeColor = accentEmerald,
            body = body,
            onCopy = { copyToClipboard("Homebrew Test Report", report) }
        )
    }

    private fun openDebugConsoleDialog() {
        val filterInput = EditText(this).apply {
            hint = "Filter logs (ELF, ERROR, GPU, RUNTIME, SYSCALL)..."
            textSize = 11.5f
            typeface = Typeface.MONOSPACE
            setTextColor(colorTextBright)
            setHintTextColor(colorTextDim)
            setPadding(dp(10), dp(7), dp(10), dp(7))
            background = flatBox(colorBgEditor, colorBorderStrong, dp(4))
        }
        val logView = TextView(this).apply {
            typeface = Typeface.MONOSPACE
            textSize = 10.5f
            setBackgroundColor(colorBgEditor)
            setPadding(dp(10), dp(8), dp(10), dp(8))
            setLineSpacing(dp(2).toFloat(), 1.06f)
            text = colorizeConsoleText(nativeHomebrewGetDebugLog("").ifEmpty { "(no logs yet)" })
        }
        val btnRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(dp(0), dp(8), dp(0), dp(8))
        }
        btnRow.addView(makeDialogBtn("Apply Filter", colorBgPrimaryBtn, accentBlue, colorTextBright) {
            val filtered = nativeHomebrewGetDebugLog(filterInput.text.toString()).ifEmpty { "(no matching logs)" }
            logView.text = colorizeConsoleText(filtered)
        })
        btnRow.addView(makeDialogBtn("Clear", colorBgControl, accentCoral, accentCoral) {
            nativeHomebrewClearLog()
            logView.text = colorizeConsoleText("(cleared)")
        })
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(12), dp(10), dp(12), dp(10))
            addView(filterInput)
            addView(btnRow)
            addView(ScrollView(this@MainActivity).apply {
                background = flatBox(colorBgEditor, colorBorder, dp(4))
                addView(logView)
            }, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(250)))
        }
        showStyledDialog(
            title = "Debug Console",
            badge = "LOGS",
            badgeColor = accentCyan,
            body = root,
            onCopy = { copyToClipboard("PS2SDK Debug Console", logView.text.toString()) }
        )
    }

    private fun openPerfMonitorDialog() {
        val report = nativeHomebrewGetPerfReport()
        val view = TextView(this).apply {
            typeface = Typeface.MONOSPACE
            textSize = 11f
            setBackgroundColor(colorBgEditor)
            setPadding(dp(12), dp(10), dp(12), dp(10))
            setLineSpacing(dp(2).toFloat(), 1.1f)
            text = colorizeConsoleText(report)
        }
        val body = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(12), dp(10), dp(12), dp(10))
            addView(ScrollView(this@MainActivity).apply {
                background = flatBox(colorBgEditor, colorBorder, dp(4))
                addView(view)
            }, LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(250)))
        }
        showStyledDialog(
            title = "Real Performance Monitor",
            badge = "METRICS",
            badgeColor = accentAmber,
            body = body,
            onCopy = { copyToClipboard("PS2SDK Perf Report", report) }
        )
    }
}
