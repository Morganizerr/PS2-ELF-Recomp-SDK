package com.ps2recomp.sdk

import android.app.Activity
import android.content.Intent
import android.content.res.Configuration
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Bundle
import android.os.ParcelFileDescriptor
import android.provider.OpenableColumns
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.HorizontalScrollView
import android.widget.ImageView
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import java.io.File
import java.util.concurrent.Executors

/**
 * PS2 ELF Recomp SDK — Android DeX / Console UI (v0.5.0).
 * PS5-inspired obsidian-navy glass theme with adaptive dual-pane Overview
 * on wide screens (Samsung DeX / landscape), launcher logo, zero-copy ISO9660
 * streaming, and full untruncated C++20 export.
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

    private lateinit var dualPaneContainer: LinearLayout
    private lateinit var singlePaneCard: LinearLayout
    private lateinit var singlePaneTitle: TextView
    private lateinit var singlePaneOutput: TextView

    private lateinit var leftPaneTitle: TextView
    private lateinit var leftPaneOutput: TextView
    private lateinit var rightPaneTitle: TextView
    private lateinit var rightPaneOutput: TextView

    private val tabButtons = mutableListOf<Button>()
    private val tabUnderlines = mutableListOf<View>()
    private val worker = Executors.newSingleThreadExecutor()

    private var openPfd: ParcelFileDescriptor? = null
    private var selectedFilePath: String = ""  // empty => built-in clean-room demo ELF
    private var activeTab: Int = 0
    private var lastExportText: String = ""

    // Palette — PS5 obsidian glass + electric cyan-blue
    private val colorBgTop = Color.parseColor("#040914")
    private val colorBgMid = Color.parseColor("#091A34")
    private val colorBgBot = Color.parseColor("#050C1A")
    private val colorGlassFill = Color.parseColor("#B80F1E33")
    private val colorGlassStroke = Color.parseColor("#4438BDF8")
    private val colorGlassStrong = Color.parseColor("#CC12243D")
    private val colorPillIdle = Color.parseColor("#6612243D")
    private val colorPillActive = Color.parseColor("#3838BDF8")
    private val colorCyan = Color.parseColor("#38BDF8")
    private val colorBlueAccent = Color.parseColor("#2563EB")
    private val colorPurpleAccent = Color.parseColor("#6D28D9")
    private val colorGreenAccent = Color.parseColor("#059669")
    private val colorTextPrimary = Color.parseColor("#F1F5F9")
    private val colorTextMuted = Color.parseColor("#94A3B8")
    private val colorCodeText = Color.parseColor("#DCE8F7")

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = GradientDrawable(
                GradientDrawable.Orientation.TL_BR,
                intArrayOf(colorBgTop, colorBgMid, colorBgBot)
            )
            setPadding(dp(20), dp(14), dp(20), dp(12))
        }

        // ── Top Bar ──────────────────────────────────────────────────────────
        val topBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, 0, 0, dp(12))
        }

        val brandRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        brandRow.addView(ImageView(this).apply {
            setImageResource(R.drawable.app_logo)
            scaleType = ImageView.ScaleType.FIT_CENTER
            layoutParams = LinearLayout.LayoutParams(dp(38), dp(38)).apply {
                marginEnd = dp(10)
            }
        })
        val brandTextCol = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
        }
        brandTextCol.addView(TextView(this).apply {
            text = "PS2 ELF Recomp SDK"
            setTextColor(colorTextPrimary)
            textSize = 15.5f
            setTypeface(null, Typeface.BOLD)
        })
        brandTextCol.addView(TextView(this).apply {
            text = "v${nativeGetSdkVersion().substringBefore(" ")} • ARM64 Studio"
            setTextColor(colorTextMuted)
            textSize = 10.5f
        })
        brandRow.addView(brandTextCol)
        topBar.addView(brandRow)

        topBar.addView(spacer(dp(16)))

        // Center Pill Tabs
        val tabScroll = HorizontalScrollView(this).apply {
            isHorizontalScrollBarEnabled = false
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        val tabRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        val tabNames = listOf("Overview", "Disassembly", "C++20 Code", "Unsupported", "Vulkan & Perf")
        tabNames.forEachIndexed { idx, name ->
            val wrapper = LinearLayout(this).apply {
                orientation = LinearLayout.VERTICAL
                gravity = Gravity.CENTER_HORIZONTAL
            }
            val btn = Button(this).apply {
                text = name
                isAllCaps = false
                setTextColor(colorTextPrimary)
                textSize = 12f
                background = roundedBox(colorPillIdle, Color.TRANSPARENT, dp(16))
                setPadding(dp(14), dp(6), dp(14), dp(6))
                minHeight = dp(32)
                minimumHeight = dp(32)
                setOnClickListener { refreshTab(idx) }
            }
            val underline = View(this).apply {
                layoutParams = LinearLayout.LayoutParams(dp(26), dp(2)).apply {
                    topMargin = dp(3)
                }
                background = roundedBox(Color.TRANSPARENT, Color.TRANSPARENT, dp(2))
            }
            tabButtons.add(btn)
            tabUnderlines.add(underline)
            wrapper.addView(btn)
            wrapper.addView(underline)
            tabRow.addView(wrapper)
            if (idx < tabNames.lastIndex) tabRow.addView(spacer(dp(6)))
        }
        tabScroll.addView(tabRow)
        topBar.addView(tabScroll)

        // Right GPU Status Pill
        gpuBadgeView = TextView(this).apply {
            text = "ARM64 • Vulkan"
            setTextColor(colorCyan)
            textSize = 11f
            setTypeface(null, Typeface.BOLD)
            background = roundedBox(colorPillIdle, colorGlassStroke, dp(14))
            setPadding(dp(10), dp(5), dp(10), dp(5))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { marginStart = dp(10) }
        }
        topBar.addView(gpuBadgeView)
        root.addView(topBar)

        // ── Hero Target Card ─────────────────────────────────────────────────
        val heroCard = LinearLayout(this).apply {
            orientation = if (isWideLayout()) LinearLayout.HORIZONTAL else LinearLayout.VERTICAL
            gravity = if (isWideLayout()) Gravity.CENTER_VERTICAL else Gravity.START
            background = roundedBox(colorGlassStrong, colorGlassStroke, dp(16))
            setPadding(dp(16), dp(14), dp(16), dp(14))
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT,
                LinearLayout.LayoutParams.WRAP_CONTENT
            ).apply { bottomMargin = dp(12) }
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
            background = roundedBox(colorBgTop, colorGlassStroke, dp(12))
            setPadding(dp(3), dp(3), dp(3), dp(3))
            layoutParams = LinearLayout.LayoutParams(dp(58), dp(58)).apply {
                marginEnd = dp(14)
            }
        })

        val heroInfoCol = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        heroTitleView = TextView(this).apply {
            text = "demo_cleanroom.elf"
            setTextColor(colorTextPrimary)
            textSize = 18.5f
            setTypeface(null, Typeface.BOLD)
            maxLines = 1
        }
        heroMetaView = TextView(this).apply {
            text = "Built-in clean-room ELF32 • Ready for static recompilation"
            setTextColor(colorTextMuted)
            textSize = 12f
        }
        val chipsRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(0, dp(6), 0, 0)
        }
        modeChipView = makeChip("Built-in Demo", colorCyan)
        chipsRow.addView(modeChipView)
        chipsRow.addView(spacer(dp(6)))
        chipsRow.addView(makeChip("EE R5900", colorTextPrimary))
        chipsRow.addView(spacer(dp(6)))
        chipsRow.addView(makeChip("C++20 Export", colorTextPrimary))

        heroInfoCol.addView(heroTitleView)
        heroInfoCol.addView(heroMetaView)
        heroInfoCol.addView(chipsRow)
        heroLeft.addView(heroInfoCol)
        heroCard.addView(heroLeft)

        // Hero Action Buttons
        val actionScroll = HorizontalScrollView(this).apply {
            isHorizontalScrollBarEnabled = false
        }
        val actionRow = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        actionRow.addView(makeActionButton("Pick ELF / ISO", colorBlueAccent, colorCyan) { openFilePicker() })
        actionRow.addView(spacer(dp(8)))
        actionRow.addView(makeActionButton("Extract BOOT2 ELF", colorPurpleAccent, colorGlassStroke) { extractBootElfFromSelectedIso() })
        actionRow.addView(spacer(dp(8)))
        actionRow.addView(makeActionButton("Save .cpp", colorGreenAccent, colorGlassStroke) { exportCpp() })
        actionRow.addView(spacer(dp(8)))
        actionRow.addView(makeActionButton("Reset Demo", colorPillIdle, colorGlassStroke) {
            closeCurrentFd()
            selectedFilePath = ""
            heroTitleView.text = "demo_cleanroom.elf"
            heroMetaView.text = "Built-in clean-room ELF32 • Ready for static recompilation"
            modeChipView.text = "Built-in Demo"
            refreshTab(activeTab)
        })
        actionScroll.addView(actionRow)
        heroCard.addView(actionScroll)
        root.addView(heroCard)

        // ── Dual-Pane Overview (DeX / Landscape) ─────────────────────────────
        dualPaneContainer = LinearLayout(this).apply {
            orientation = if (isWideLayout()) LinearLayout.HORIZONTAL else LinearLayout.VERTICAL
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
            )
        }

        val leftCard = buildGlassPane(
            initialTitle = "R5900 Disassembly",
            badge = "Live Decode"
        )
        leftPaneTitle = leftCard.title
        leftPaneOutput = leftCard.output

        val rightCard = buildGlassPane(
            initialTitle = "C++20 Code",
            badge = "Static Recomp"
        )
        rightPaneTitle = rightCard.title
        rightPaneOutput = rightCard.output

        dualPaneContainer.addView(leftCard.view, paneParams(first = true))
        dualPaneContainer.addView(rightCard.view, paneParams(first = false))
        root.addView(dualPaneContainer)

        // ── Single-Pane Console (Tabs 1–4) ───────────────────────────────────
        val single = buildGlassPane(
            initialTitle = "Console Output",
            badge = "v0.5.0"
        )
        singlePaneCard = single.view
        singlePaneTitle = single.title
        singlePaneOutput = single.output
        singlePaneCard.layoutParams = LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
        )
        singlePaneCard.visibility = View.GONE
        root.addView(singlePaneCard)

        // Subtle Footer
        root.addView(TextView(this).apply {
            text = "PS2 ELF Recomp SDK v0.5.0  •  Zero-Copy ISO9660 Streaming  •  Full Untruncated C++20 Export"
            setTextColor(Color.parseColor("#64748B"))
            textSize = 10.5f
            setPadding(dp(4), dp(8), 0, 0)
        })

        setContentView(root)
        loadGpuBadgeAsync()
        refreshTab(0)
    }

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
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
            if (first) marginEnd = dp(6) else marginStart = dp(6)
        }
    } else {
        LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f).apply {
            if (first) bottomMargin = dp(8)
        }
    }

    private data class GlassPane(
        val view: LinearLayout,
        val title: TextView,
        val output: TextView
    )

    private fun buildGlassPane(initialTitle: String, badge: String): GlassPane {
        val card = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            background = roundedBox(colorGlassFill, colorGlassStroke, dp(14))
            setPadding(dp(14), dp(12), dp(14), dp(12))
        }
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, 0, 0, dp(8))
        }
        val titleView = TextView(this).apply {
            text = initialTitle
            setTextColor(colorTextPrimary)
            textSize = 13.5f
            setTypeface(null, Typeface.BOLD)
            layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
        }
        header.addView(titleView)
        header.addView(makeChip(badge, colorCyan))
        card.addView(header)

        val scroll = ScrollView(this).apply {
            layoutParams = LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
            )
        }
        val outputView = TextView(this).apply {
            setTextColor(colorCodeText)
            textSize = 11.5f
            typeface = Typeface.MONOSPACE
            setTextIsSelectable(true)
        }
        scroll.addView(outputView)
        card.addView(scroll)
        return GlassPane(card, titleView, outputView)
    }

    private fun makeChip(label: String, textColor: Int): TextView = TextView(this).apply {
        text = label
        setTextColor(textColor)
        textSize = 10.5f
        setTypeface(null, Typeface.BOLD)
        background = roundedBox(Color.parseColor("#551E3A5F"), Color.parseColor("#5538BDF8"), dp(10))
        setPadding(dp(8), dp(3), dp(8), dp(3))
    }

    private fun makeActionButton(label: String, bg: Int, stroke: Int, onClick: () -> Unit): Button =
        Button(this).apply {
            text = label
            isAllCaps = false
            setTextColor(Color.WHITE)
            textSize = 12f
            setTypeface(null, Typeface.BOLD)
            background = roundedBox(bg, stroke, dp(12))
            setPadding(dp(14), dp(8), dp(14), dp(8))
            setOnClickListener { onClick() }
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
        tabButtons.forEachIndexed { i, b ->
            val selected = (i == tab)
            b.background = roundedBox(
                if (selected) colorPillActive else colorPillIdle,
                if (selected) colorCyan else Color.TRANSPARENT,
                dp(16)
            )
            tabUnderlines[i].background = roundedBox(
                if (selected) colorCyan else Color.TRANSPARENT,
                Color.TRANSPARENT,
                dp(2)
            )
        }

        val path = selectedFilePath
        if (tab == 0) {
            dualPaneContainer.visibility = View.VISIBLE
            singlePaneCard.visibility = View.GONE
            leftPaneOutput.text = "Loading on background thread..."
            rightPaneOutput.text = "Preparing preview..."
            worker.execute {
                val summary = nativeInspectTab(path, 0)
                val disasmOrSummary = if (summary.startsWith("=== ISO9660")) summary else nativeInspectTab(path, 1)
                val cppOrSummary = if (summary.startsWith("=== ISO9660")) summary else nativeInspectTab(path, 2)
                runOnUiThread {
                    if (summary.startsWith("=== ISO9660")) {
                        leftPaneTitle.text = "ISO9660 Disc Summary"
                        rightPaneTitle.text = "Next Step"
                        leftPaneOutput.text = summary
                        rightPaneOutput.text = "Tap \"Extract BOOT2 ELF\" in the card above to extract and statically recompile the main PS2 executable."
                    } else {
                        leftPaneTitle.text = "R5900 Disassembly"
                        rightPaneTitle.text = "C++20 Code Preview"
                        leftPaneOutput.text = disasmOrSummary
                        rightPaneOutput.text = cppOrSummary
                    }
                }
            }
            return
        }

        dualPaneContainer.visibility = View.GONE
        singlePaneCard.visibility = View.VISIBLE
        val title = when (tab) {
            1 -> "R5900 Disassembly"
            2 -> "C++20 Code (24 KB Preview — tap Save .cpp for full export)"
            3 -> "Unsupported R5900 Report"
            else -> "Vulkan Capabilities & Profiler Telemetry"
        }
        singlePaneTitle.text = title
        singlePaneOutput.text = "Loading on background thread..."
        worker.execute {
            val text = if (tab == 4) {
                nativeProbeVulkanAndPerf()
            } else {
                nativeInspectTab(path, tab)
            }
            runOnUiThread { singlePaneOutput.text = text }
        }
    }

    private fun extractBootElfFromSelectedIso() {
        val isoPath = selectedFilePath
        if (isoPath.isEmpty()) {
            showSingleMessage("Notice", "Pick an .iso file first using \"Pick ELF / ISO\".")
            return
        }
        showSingleMessage("Extracting BOOT2 ELF", "Streaming BOOT2 ELF from ISO on background thread...")
        val outFile = File(cacheDir, "extracted_boot2.elf")
        worker.execute {
            val result = nativeExtractBootElf(isoPath, outFile.absolutePath)
            runOnUiThread {
                if (result == outFile.absolutePath && outFile.exists()) {
                    closeCurrentFd()
                    selectedFilePath = outFile.absolutePath
                    heroTitleView.text = "extracted_boot2.elf"
                    heroMetaView.text = "${formatSize(outFile.length())} • Extracted from ISO9660"
                    modeChipView.text = "ELF32 Ready"
                    refreshTab(0)
                } else {
                    showSingleMessage("Extract Error", result)
                }
            }
        }
    }

    private fun exportCpp() {
        val path = selectedFilePath
        showSingleMessage("C++20 Export", "Generating full untruncated C++20 export...")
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
        singlePaneTitle.text = title
        singlePaneOutput.text = message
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
                        runOnUiThread {
                            heroTitleView.text = displayName
                            heroMetaView.text = "${formatSize(sizeBytes)} • Loaded via zero-copy descriptor"
                            modeChipView.text = "Zero-Copy"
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
