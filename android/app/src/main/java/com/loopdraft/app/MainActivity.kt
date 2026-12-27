package com.loopdraft.app

import android.content.Intent
import android.media.AudioManager
import android.net.Uri
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.util.Log
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.core.content.FileProvider
import java.io.File

class MainActivity : ComponentActivity() {
    private val state = AppState()
    private var selfTest = false
    private var jungleShot = false
    private var fourShot = false

    // "LOAD WAV" in the break slicer: the system file picker, then a private copy the engine can open by path.
    private val pickBreak = registerForActivityResult(ActivityResultContracts.GetContent()) { uri -> if (uri != null) loadBreak(uri) }

    // ---------------------------------------------------------------- library of presets and grooves
    // Built-in ones are assets (the repository's content/library and content/studio folders), the user's own are files in the app's folder.
    private val pickContent = registerForActivityResult(ActivityResultContracts.GetContent()) { uri -> if (uri != null) importContentFile(uri) }
    private fun libraryDir() = File(filesDir, "library").apply { mkdirs() }

    private fun header(text: String): Triple<String, String, String>? = try {
        val o = org.json.JSONObject(text)
        Triple(o.getString("kind").lowercase(), o.getString("name"), o.optString("style", ""))
    } catch (e: Exception) { null }

    private fun assetJsons(dir: String, out: MutableList<String>) {
        for (n in assets.list(dir) ?: emptyArray()) {
            val p = "$dir/$n"
            if (n.endsWith(".json")) out.add(p) else if (!n.contains('.')) assetJsons(p, out)
        }
    }

    // Reading and parsing well over a hundred small files is kept off the screen's thread, so it never delays the first frame.
    private fun refreshLibrary(done: () -> Unit = {}) {
        Thread {
            val items = mutableListOf<LibItem>()
            val infos = mutableListOf<GrooveInfo>()      // which tracks of each groove hold something: for NOTES > GROOVES
            val builtIn = mutableListOf<String>()
            // content/studio: what needs the real instruments. A groove that is in both folders is taken from there: it is
            // the same groove, played by a band.
            for (d in listOf("studio/instruments", "studio/drumkits", "studio/grooves", "library")) try { assetJsons(d, builtIn) } catch (e: Exception) { }
            val seen = HashSet<String>()
            for (p in builtIn) {
                val text = try { assets.open(p).bufferedReader().use { it.readText() } } catch (e: Exception) { continue }
                val h = header(text) ?: continue
                if (!seen.add(h.first + ":" + h.second)) continue
                val item = LibItem(h.first, h.second, h.third, false, p)
                items.add(item)
                if (item.kind == "groove") { val g = grooveInfo(item, text); if (g != null) infos.add(g) }
            }
            for (f in (libraryDir().listFiles() ?: emptyArray()).filter { it.isFile && it.name.endsWith(".json") }.sortedBy { it.name }) {
                val text = try { f.readText() } catch (e: Exception) { continue }
                val h = header(text) ?: continue
                val item = LibItem(h.first, h.second, h.third, true, f.absolutePath)
                items.add(item)
                if (item.kind == "groove") { val g = grooveInfo(item, text); if (g != null) infos.add(g) }
            }
            val sorted = items.sortedWith(compareBy({ it.kind }, { !it.user }, { it.style }, { it.name }))
            // One example per style (content/styles/styles.json). Its grooves are listed main part first.
            val styleList = try { parseStyles(assets.open("styles/styles.json").bufferedReader().use { it.readText() }) } catch (e: Exception) { emptyList() }
            val rank = HashMap<String, Int>()
            for (st in styleList) st.grooves.forEachIndexed { i, n -> rank[n] = i }
            val parts = infos.sortedWith(compareBy({ it.item.style }, { it.set }, { rank[it.item.name] ?: 99 }, { it.item.name }))
            runOnUiThread {
                state.library.clear()
                state.library.addAll(sorted)
                state.grooveInfos.clear()
                state.grooveInfos.addAll(parts)
                state.styles = styleList
                done()
            }
        }.start()
    }

    // The techno database (content/techno/pack): a list of genres, patterns and songs, and the MIDI files in one block.
    private fun loadTechno(done: () -> Unit = {}) {
        Thread {
            val pack = try {
                val json = assets.open("techno/pack/techno.json").bufferedReader().use { it.readText() }
                val blob = assets.open("techno/pack/techno.pack").use { it.readBytes() }
                parseTechnoPack(json, blob)
            } catch (e: Exception) { null }
            runOnUiThread {
                state.techno = pack
                Log.i("LoopDraft", "techno genres=${pack?.genres?.size ?: 0} patterns=${pack?.patterns?.size ?: 0} songs=${pack?.songs?.size ?: 0}")
                done()
            }
        }.start()
    }

    private fun libText(item: LibItem): String? = try {
        if (item.user) File(item.path).readText() else assets.open(item.path).bufferedReader().use { it.readText() }
    } catch (e: Exception) { null }

    private fun loadLibItem(item: LibItem) {
        val text = libText(item)
        val err = if (text == null) "could not be read" else Native.importContent(text, state.scene, state.synth, state.libTempoKey)
        state.libMsg = if (err.isEmpty()) "Loaded \"${item.name}\". UNDO takes it back." else "\"${item.name}\" has an error: $err"
        if (err.isEmpty() && item.kind == "groove") { state.drumBar = 0; state.rollPage = 0 }
        state.rev++
    }

    private fun userFile(kind: String, name: String) = File(libraryDir(), "$kind-${cleanName(name).replace(' ', '_')}.json")

    private fun saveLibItem(kind: String, raw: String) {
        val name = cleanName(raw)
        if (name.isEmpty()) { state.libMsg = "Give it a name first."; return }
        val text = Native.exportContent(when (kind) { "instrument" -> 0; "drumkit" -> 1; else -> 2 }, state.scene, state.synth, name)
        val ok = text.isNotEmpty() && try { userFile(kind, name).writeText(text); true } catch (e: Exception) { false }
        state.libMsg = if (ok) "Saved \"$name\"." else "Could not save."
        refreshLibrary()
    }

    private fun deleteLibItem(item: LibItem) {
        if (item.user) File(item.path).delete()
        state.libMsg = "Deleted \"${item.name}\"."
        refreshLibrary()
    }

    private fun readLimited(input: java.io.InputStream, max: Int): ByteArray {
        val out = java.io.ByteArrayOutputStream()
        val buf = ByteArray(1 shl 14)
        while (out.size() <= max) {
            val n = input.read(buf)
            if (n < 0) break
            out.write(buf, 0, n)
        }
        return out.toByteArray()
    }

    private fun importContentFile(uri: Uri) {
        val limit = 2 * 1024 * 1024
        val text = try {
            contentResolver.openInputStream(uri)?.use { input ->
                val bytes = readLimited(input, limit)
                if (bytes.size > limit) null else String(bytes, Charsets.UTF_8)
            }
        } catch (e: Exception) { null }
        if (text == null) { state.libMsg = "Could not read this file (it must be a .json of at most 2 MB)."; return }
        val err = Native.checkContent(text)
        val h = header(text)
        if (err.isNotEmpty() || h == null) { state.libMsg = "This file has an error: ${if (err.isNotEmpty()) err else "kind or name is missing"}"; return }
        val ok = try { userFile(h.first, h.second).writeText(text); true } catch (e: Exception) { false }
        state.libMsg = if (ok) "Added ${h.first} \"${h.second}\" to the library." else "Could not save the file."
        if (ok) state.libOpen = h.first
        refreshLibrary()
    }

    // Named projects live as files in the app's own folder: <name>.ldp, plus <name>.ldp.break.wav for an own break.
    private fun projectDir() = File(filesDir, "projects").apply { mkdirs() }
    private fun projectFile(name: String) = File(projectDir(), "$name.ldp")
    private fun cleanName(name: String) = name.trim().filter { it.isLetterOrDigit() || it in " -_" }.take(32)

    private fun refreshProjects() {
        val names = (projectDir().listFiles() ?: emptyArray()).filter { it.isFile && it.name.endsWith(".ldp") }
            .sortedByDescending { it.lastModified() }.map { it.name.removeSuffix(".ldp") }
        state.projects.clear()
        state.projects.addAll(names)
    }

    private fun saveProject(raw: String) {
        val name = cleanName(raw)
        if (name.isEmpty()) { state.projectMsg = "Give the project a name first."; return }
        val existed = projectFile(name).exists()
        val ok = Native.saveProjectCopy(projectFile(name).absolutePath)
        state.projectMsg = if (!ok) "Could not save." else if (existed) "Saved over \"$name\"." else "Saved as \"$name\"."
        refreshProjects()
    }

    private fun openProject(name: String) {
        val ok = Native.openProject(projectFile(name).absolutePath)
        state.projectMsg = if (ok) "Opened \"$name\". UNDO goes back to what was open before." else "Could not open \"$name\"."
        if (ok) { state.projectName = name; state.scene = 0; state.drumBar = 0; state.rollPage = 0; state.selChainPos = 0 }
        state.rev++
    }

    private fun deleteProject(name: String) {
        projectFile(name).delete()
        File(projectDir(), "$name.ldp.break.wav").delete()
        state.projectMsg = "Deleted \"$name\"."
        refreshProjects()
    }

    private fun loadBreak(uri: Uri) {
        val tmp = File(cacheDir, "break_in.wav")
        val ok = try {
            var total = 0L
            contentResolver.openInputStream(uri)?.use { input ->
                tmp.outputStream().use { out ->
                    val buf = ByteArray(1 shl 16)
                    while (true) {
                        val n = input.read(buf)
                        if (n < 0) break
                        total += n
                        if (total > 40L * 1024 * 1024) throw java.io.IOException("too large")
                        out.write(buf, 0, n)
                    }
                }
            } != null && Native.loadJungleBreakWav(tmp.absolutePath)
        } catch (e: Exception) {
            false
        }
        tmp.delete()
        state.drumMsg = if (ok) "" else "Could not use this file. It has to be a WAV of at most 24 seconds."
        state.rev++
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        volumeControlStream = AudioManager.STREAM_MUSIC
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)

        // Options used by the automated test on GitHub (android/ci/smoke.sh). Normal starts have none of them.
        val tab = intent?.getIntExtra("tab", -1) ?: -1
        if (tab in 0..5) state.tab = tab
        if (intent?.getBooleanExtra("roll", false) == true) state.rollMode = true
        selfTest = intent?.getBooleanExtra("selftest", false) == true
        jungleShot = intent?.getBooleanExtra("jungle", false) == true
        fourShot = intent?.getBooleanExtra("four", false) == true
        val createdAt = android.os.SystemClock.uptimeMillis()
        state.onFirstFrame = { Log.i("LoopDraft", "first frame after ${android.os.SystemClock.uptimeMillis() - createdAt} ms") }
        state.onExport = { kind -> export(kind) }
        state.onSaveProject = { name -> saveProject(name) }
        state.onOpenProject = { name -> openProject(name) }
        state.onDeleteProject = { name -> deleteProject(name) }
        refreshProjects()
        state.onLibLoad = { item -> loadLibItem(item) }
        state.onLibSave = { kind, name -> saveLibItem(kind, name) }
        state.onLibDelete = { item -> deleteLibItem(item) }
        state.onLibImport = { try { pickContent.launch("*/*") } catch (e: Exception) { state.libMsg = "No file picker on this device." } }
        state.libText = { item -> libText(item) }
        refreshLibrary()
        loadTechno()
        state.onLoadBreak = { try { pickBreak.launch("audio/*") } catch (e: Exception) { state.drumMsg = "No file picker on this device." } }

        val skinPrefs = getSharedPreferences("loopdraft_skin", MODE_PRIVATE)
        state.skin = SkinConfig.decode(skinPrefs.getString("config", null))
        state.onSkinChanged = { cfg -> skinPrefs.edit().putString("config", cfg.encode()).apply() }
        state.prefs = UiPrefs.decode(skinPrefs.getString("feel", null))
        state.onPrefsChanged = { p -> skinPrefs.edit().putString("feel", p.encode()).apply() }
        // the app opens on the screen it was left on
        if ((intent?.getIntExtra("tab", -1) ?: -1) < 0) state.tab = skinPrefs.getInt("tab", 0).coerceIn(0, 5)
        // test options: the setup dialog, a size, a layer of the drum and synth screens
        if (intent?.getBooleanExtra("setup", false) == true) state.showSkinStudio = true
        val uiSize = intent?.getIntExtra("uisize", -1) ?: -1
        if (uiSize >= 0) state.prefs = state.prefs.copy(scale = uiSize.coerceIn(0, 2))
        if (intent?.getBooleanExtra("lefthand", false) == true) state.prefs = state.prefs.copy(leftHanded = true)
        val rig = intent?.getIntExtra("rig", -1) ?: -1
        if (rig >= 0) state.skin = SKIN_PRESETS[rig.coerceIn(0, SKIN_PRESETS.size - 1)].config
        // which track the screens are about, and which page of the SOUND screen
        val track = intent?.getIntExtra("track", -1) ?: -1
        if (track >= 0) state.pickTrack(track)
        val page = intent?.getIntExtra("page", -1) ?: -1
        if (page >= 0) { state.soundPage = page.coerceIn(0, 2); state.drumSoundPage = page.coerceIn(0, 1); state.browsePage = page.coerceIn(0, 1); state.mixPage = page.coerceIn(0, 1) }
        // NOTES > GROOVES, SOUND > MORE, the piano roll's note length, a style that is unfolded
        if (intent?.getBooleanExtra("grooves", false) == true) state.groovePicker = true
        intent?.getStringExtra("gstyle")?.let { state.grooveStyle = it.replace('_', ' ') }
        if (intent?.getBooleanExtra("gopen", false) == true) state.grooveStyleOpen = true
        if (intent?.getBooleanExtra("allparts", false) == true) state.grooveAllParts = true
        if (intent?.getBooleanExtra("shelf", false) == true) state.shelfOpen = true
        intent?.getStringExtra("family")?.let { state.shelfFamily = it }
        // the family of real instruments, the list of real drums for a pad, which styles are listed
        intent?.getStringExtra("realfamily")?.let { state.realFamily = it }
        if (intent?.getBooleanExtra("hits", false) == true) state.hitOpen = true
        val selPad = intent?.getIntExtra("pad", -1) ?: -1
        if (selPad >= 0) state.selPad = selPad.coerceIn(0, 7)
        val styleFilter = intent?.getIntExtra("stylefilter", -1) ?: -1
        if (styleFilter >= 0) state.styleFilter = styleFilter.coerceIn(0, 2)
        val noteLen = intent?.getIntExtra("notelen", -1) ?: -1
        if (noteLen > 0) state.noteLen = noteLen.coerceIn(1, 16)
        val styleSel = intent?.getIntExtra("stylesel", -1) ?: -1
        if (styleSel >= 0) state.styleSel = styleSel
        val slot = intent?.getIntExtra("slot", -1) ?: -1
        if (slot >= 0) state.pedalSlot = slot.coerceIn(0, 5)
        if (intent?.getBooleanExtra("picker", false) == true) state.pedalPicker = true
        val groove = intent?.getIntExtra("groove", -1) ?: -1
        if (groove >= 0) state.scene = groove.coerceIn(0, NUM_SCENES - 1)
        val genre = intent?.getIntExtra("genre", -1) ?: -1
        if (genre >= 0) state.genre = genre
        setContent { App(state) }
    }

    // Not each time the app is left: then every recording would be read again on the way back.
    override fun onTrimMemory(level: Int) {
        super.onTrimMemory(level)
        if (level >= TRIM_MEMORY_RUNNING_LOW && level != TRIM_MEMORY_UI_HIDDEN) Native.forgetSounds()
    }

    override fun onStart() {
        super.onStart()
        Native.setAudioMode(state.prefs.audio)
        Native.setAssets(assets)
        state.audioOk = Native.start(filesDir.absolutePath)
        state.info = Native.info()
        Native.setSongMode(state.songMode)
        Native.setRecording(state.rec)
        state.rev++
        if (intent?.getBooleanExtra("loop", false) == true && !state.loopOn) { state.scene = 5; state.openBar(2); state.toggleLoop() }     // test option: LOOP is on
        Log.i("LoopDraft", "boot audio=${state.audioOk} bpm=${Native.getParam(P.BPM, 0).toInt()} ${state.info}")
        Log.i("LoopDraft", "kit engine=${Native.getParam(P.DRUM_ENGINE, 0).toInt()} ownBreak=${Native.hasOwnBreak()}")
        when (intent?.getStringExtra("kit")) {     // test options: bounce the loop into the slicer, leave the slicer, come back
            "bounce" -> Log.i("LoopDraft", "kit bounce ok=${Native.resampleSceneToJungle(0)}")
            "909" -> Native.setDrumEngine(1)
            "project" -> {
                Native.setParam(P.SYN_MODE, 0, 3f); Native.setParam(P.SYN_VEC_X, 0, 0.8f); Native.setParam(P.SYN_VEC_Y, 0, 0.3f)
                Native.toggleNote(0, 0, 4, 2, false, true)
                saveProject("CI test")
                Native.resetToDemo()
                openProject("CI test")
                Log.i("LoopDraft", "project reopened mode=${Native.getParam(P.SYN_MODE, 0).toInt()} list=${state.projects.size} msg=${state.projectMsg}")
                state.pickTrack(1); state.rollMode = true
            }
            "autopick" -> {
                // test option: automate an effect-slot control and the drum hardness the way the knobs do it, then show pick mode
                Native.setFxSlot(1, 0, 5, 0.6f, 0.3f, false)
                state.selChainPos = 0
                state.addAutomation(P.FX_SLOT1_AMOUNT, 1)
                state.addAutomation(P.KIT_HARDNESS, 0)
                state.addAutomation(P.SYN_CUTOFF, 0)
                val a = Native.chainAuto(0, 1); val d = Native.chainAuto(0, 0)
                Log.i("LoopDraft", "autopick bass=${a[0].toInt()},${a[3].toInt()} drums=${d[0].toInt()} msg=${state.autoMsg}")
                state.selAutoTrack = 1; state.selAutoLane = 0
                state.pickTrack(1)
                if (intent?.getBooleanExtra("picking", false) == true) { state.pickAuto = true; state.tab = TAB_PEDALS } else state.tab = TAB_SONG
            }
            "lib" -> refreshLibrary {
                // test option: load a built-in groove, save the bass as an own instrument and load that onto the lead
                val g = state.library.firstOrNull { it.kind == "groove" && !it.user }
                if (g != null) loadLibItem(g)
                val grooveMsg = state.libMsg
                val text = Native.exportContent(0, state.scene, 0, "CI bass")
                userFile("instrument", "CI bass").writeText(text)
                refreshLibrary {
                    state.pickTrack(2)
                    val mine = state.library.firstOrNull { it.user && it.kind == "instrument" }
                    if (mine != null) loadLibItem(mine)
                    var bad = 0
                    for (it in state.library) { val t = libText(it); if (t == null || Native.checkContent(t).isNotEmpty()) bad++ }
                    Log.i("LoopDraft", "lib items=${state.library.size} bad=$bad groove=[$grooveMsg] own=[${state.libMsg}] bpm=${Native.getParam(P.BPM, 0).toInt()}")
                    state.libOpen = "groove"; state.browsePage = 1
                }
            }
            "dsyncheck" -> Log.i("LoopDraft", "dsyn after restart engine=${Native.getParam(P.DRUM_ENGINE, 0).toInt()} pad0=${Native.padIsSynth(0)}")
            "dsyn" -> {
                Native.setDrumEngine(5); Native.applyDrumSynthTemplate(0, 3); Native.setParam(P.KIT_HARDNESS, 0, 0.4f)
                state.selPad = 0; state.showDrumSynth = true
                Log.i("LoopDraft", "dsyn engine=${Native.getParam(P.DRUM_ENGINE, 0).toInt()} pad0=${Native.padIsSynth(0)}")
            }
            "slicer" -> { Native.setDrumEngine(4); Log.i("LoopDraft", "kit back in slicer ownBreak=${Native.hasOwnBreak()}") }
            "mode" -> {                              // test option: put one of the eight synths on the selected synth track
                val m = (intent?.getIntExtra("mode", 0) ?: 0).coerceIn(0, 7)
                Native.beginEdit(); Native.setParam(P.SYN_MODE, state.synth, m.toFloat())
                Log.i("LoopDraft", "mode synth=${state.synth} now=${Native.getParam(P.SYN_MODE, state.synth).toInt()}")
            }
            "pedals" -> {
                // test option: a full board on the bass, with characters, a pedal in time and one that keeps the lows; read it back
                val want = listOf(33 to 2, 34 to 1, 4 to 3, 18 to 0, 20 to 3, 37 to 1)
                want.forEachIndexed { i, tv ->
                    Native.setFxSlot(1, i, tv.first, 0.6f, 0.45f, false)
                    Native.setFxVoice(1, i, tv.second)
                }
                Native.setFxFlags(1, 3, 2); Native.setFxFlags(1, 0, 1)
                Native.beginEdit(); Native.setParam(fxKnobId(4, 3), 1, 0.8f); Native.setParam(fxKnobId(2, 4), 1, 0.7f)
                val back = (0 until 6).map { readPedal(1, it) }
                Log.i("LoopDraft", "pedals types=${back.joinToString(",") { it.type.toString() }} voices=${back.joinToString(",") { it.voice.toString() }} " +
                    "flags=${back[0].flags},${back[3].flags} p4=${back[4].p4} mix=${back[2].mix} sync18=${Native.fxCanSync(18, 0)} sync33=${Native.fxCanSync(33, 0)} n33=${Native.fxVoices(33)}")
                state.pickTrack(1)
            }
            "lfo" -> {
                // test option: two LFOs, one on the bass's filter, one on a pedal's control; the third stays free
                Native.setFxSlot(1, 0, 4, 0.6f, 0.4f, false)
                Native.setLfo(0, P.SYN_CUTOFF, 0, 1, true, 0.5f, 0.6f, true)
                Native.setLfo(1, fxKnobId(0, 1), 1, 0, false, 0.3f, 0.4f, true)
                val a = Native.lfo(0); val b = Native.lfo(1); val c = Native.lfo(2)
                Log.i("LoopDraft", "lfo a=${a[0].toInt()},${a[2].toInt()} b=${b[0].toInt()},${b[1].toInt()} c=${c[0].toInt()} can=${Native.lfoCanMove(P.SYN_CUTOFF)},${Native.lfoCanMove(P.SYN_ATTACK)} name=[${controlName(b[0].toInt(), b[1].toInt())}]")
                state.pickTrack(1); state.selLfo = 1; state.mixPage = 1
                if (intent?.getBooleanExtra("picking", false) == true) { state.pickLfo = 2; state.tab = TAB_SOUND }
            }
            "loop" -> {
                // test option: LOOP. One tap holds the open bar, opening another one takes the loop there, the next tap lets the
                // whole groove go on. A song waits in the meantime and comes back.
                Native.copyScene(0, 5); Native.growScene(5, 4)
                state.switchSong(true); state.scene = 5; state.openBar(2)
                Thread {
                    fun ui(f: () -> Unit) { val done = java.util.concurrent.CountDownLatch(1); runOnUiThread { f(); done.countDown() }; done.await() }
                    fun bars(ms: Long): String {
                        val seen = java.util.TreeSet<Int>(); val end = System.currentTimeMillis() + ms
                        while (System.currentTimeMillis() < end) { val st = Native.currentStep(); if (Native.isPlaying() && st >= 0) seen.add(st / 16); Thread.sleep(12) }
                        return seen.joinToString("")
                    }
                    ui { state.toggleLoop() }
                    Thread.sleep(500); val one = bars(4500); val song = state.songMode; val sc = Native.currentScene()
                    ui { state.openPage(1) }
                    Thread.sleep(500); val two = bars(4500); val both = "${state.drumBar},${state.rollPage}"
                    ui { state.toggleLoop() }
                    val all = bars(8000)
                    Log.i("LoopDraft", "loop held=$one moved=$two open=$both free=$all groove=$sc song=$song/${state.songMode} on=${state.loopOn}")
                    ui { state.toggleLoop() }
                }.start()
            }
            "long" -> {
                // test option: groove H, sixteen bars long, filled by repeating groove A
                Native.copyScene(0, 7); Native.growScene(7, 16)
                state.scene = 7; state.drumBar = 9
                Log.i("LoopDraft", "long bars=${Native.sceneBars(7)} fill=${Native.partFill(7, 0)},${Native.partFill(7, 1)} first=${Native.partFill(0, 0)}")
            }
            "genre" -> refreshLibrary { loadTechno {
                // test option: build a whole song from a genre, check it is ONE undo step, and leave the song in place
                val g = state.genre
                val before = Native.getParam(P.BPM, 0).toInt()
                state.setUpGenre(g, true)
                val fills = (0 until 6).joinToString(",") { sc -> (0..4).joinToString("/") { part -> Native.partFill(sc, part).toString() } }
                val built = "bpm=${Native.getParam(P.BPM, 0).toInt()} chain=${Native.chain().size} bars=${(0 until 6).joinToString(",") { Native.sceneBars(it).toString() }} fill=$fills pedal=${readPedal(1, 0).type}"
                Native.undo()
                val undone = Native.getParam(P.BPM, 0).toInt()
                Native.redo()
                Log.i("LoopDraft", "genre $g built $built undo=${undone == before} redo=${Native.getParam(P.BPM, 0).toInt()} msg=${state.genreMsg}")
                state.styleSel = state.styleEntries().indexOfFirst { it.genre == g }; state.styleMsg = state.genreMsg
                Native.saveIfDirty()
                state.rev++
            } }
            "starter" -> refreshLibrary { loadTechno {
                state.loadStarterSong(0)
                Log.i("LoopDraft", "starter bpm=${Native.getParam(P.BPM, 0).toInt()} chain=${Native.chain().size} fill=${(0 until 4).joinToString(",") { sc -> (0..4).sumOf { part -> Native.partFill(sc, part) }.toString() }}")
                Native.saveIfDirty()
                state.rev++
            } }
            "grooves" -> refreshLibrary { loadTechno {
                // test option: NOTES > GROOVES. What a style offers the selected track; listen to the first one with its
                // own sound (the project must not change), then put it (pattern and sound, one undo step).
                val styles = state.pickStyles()
                val want = (intent?.getStringExtra("gstyle") ?: "trap").replace('_', ' ')
                val st = styles.firstOrNull { it.key == want }
                val rows = if (st == null) emptyList() else state.pickRows(st, state.track, false)
                val all = if (st == null) 0 else state.pickRows(st, state.track, true).size
                val row = rows.firstOrNull()
                state.grooveWithSound = true
                val fill0 = Native.partFill(state.scene, state.track)
                val kit0 = Native.getParam(P.DRUM_ENGINE, 0).toInt(); val mode0 = Native.getParam(P.SYN_MODE, state.synth).toInt()
                if (row != null) state.listen(row, state.track)
                val heard = Native.previewing()
                val untouched = Native.partFill(state.scene, state.track) == fill0 && Native.getParam(P.DRUM_ENGINE, 0).toInt() == kit0 && Native.getParam(P.SYN_MODE, state.synth).toInt() == mode0
                val bars = if (row == null) 0 else state.putRow(row, state.track)
                val put = "bars=$bars fill=${Native.partFill(state.scene, state.track)} kit=${Native.getParam(P.DRUM_ENGINE, 0).toInt()} mode=${Native.getParam(P.SYN_MODE, state.synth).toInt()} pad0=${Native.padIsSynth(0)}"
                Native.undo()
                val undone = Native.partFill(state.scene, state.track) == fill0 && Native.getParam(P.DRUM_ENGINE, 0).toInt() == kit0 && Native.getParam(P.SYN_MODE, state.synth).toInt() == mode0
                Native.redo()
                Native.stopTransport()
                Log.i("LoopDraft", "grooves style=$want track=${state.track} styles=${styles.size} rows=${rows.size} all=$all first=[${row?.title}] heard=$heard untouched=$untouched $put after=${Native.previewing()} undo=$undone msg=[${state.grooveMsg}]")
                state.groovePicker = true; state.grooveStyle = want
                Native.saveIfDirty()
                state.rev++
            } }
            "style" -> refreshLibrary { loadTechno {
                // test option: a style's example, first only its sound, then sound and tune; each has to be ONE undo step
                val name = (intent?.getStringExtra("stylename") ?: "Trap").replace('_', ' ')
                val entries = state.styleEntries()
                val e = entries.firstOrNull { it.name == name }
                val bpm0 = Native.getParam(P.BPM, 0).toInt()
                val fill0 = Native.partFill(0, 0)
                var line = "missing"
                if (e != null) {
                    state.applyStyle(e, false)
                    val sound = "bpm=${Native.getParam(P.BPM, 0).toInt()} kit=${Native.getParam(P.DRUM_ENGINE, 0).toInt()} notesKept=${Native.partFill(0, 0) == fill0}"
                    Native.undo()
                    val back = Native.getParam(P.BPM, 0).toInt() == bpm0
                    state.applyStyle(e, true)
                    val fills = (0 until 4).joinToString(",") { sc -> (0..4).joinToString("/") { part -> Native.partFill(sc, part).toString() } }
                    val tune = "bpm=${Native.getParam(P.BPM, 0).toInt()} chain=${Native.chain().size} bars=${(0 until 4).joinToString(",") { Native.sceneBars(it).toString() }} fill=$fills synths=${Native.getParam(P.ACTIVE_SYNTHS, 0).toInt()}"
                    Native.undo()
                    val undone = Native.getParam(P.BPM, 0).toInt() == bpm0
                    Native.redo()
                    line = "sound[$sound undo=$back] tune[$tune undo=$undone]"
                    state.styleSel = entries.indexOf(e)
                }
                Log.i("LoopDraft", "style $name entries=${entries.size} examples=${state.styles.size} $line msg=[${state.styleMsg}]")
                Native.saveIfDirty()
                state.rev++
            } }
            "allstyles" -> refreshLibrary { loadTechno {
                // test option: every style on the STYLES page builds its tune (one after the other, so the screen stays alive)
                val entries = state.styleEntries()
                val handler = Handler(Looper.getMainLooper())
                var bad = 0
                fun step(i: Int) {
                    if (i >= entries.size) {
                        state.switchSong(false)
                        state.styleMsg = ""; state.styleSel = -1
                        Log.i("LoopDraft", "allstyles entries=${entries.size} bad=$bad")
                        state.rev++
                        return
                    }
                    val e = entries[i]
                    state.applyStyle(e, true)
                    val ok = state.styleMsg.contains("SONG screen") && !state.styleMsg.contains("Not found") && (0..4).sumOf { part -> Native.partFill(0, part) } > 0
                    if (!ok) { bad++; Log.i("LoopDraft", "allstyles FAILED ${e.name}: ${state.styleMsg}") }
                    Native.undo()
                    handler.post { step(i + 1) }
                }
                step(0)
            } }
            "longnote" -> {
                // test option: notes of several lengths on the bass of groove B; one is made shorter afterwards, one crosses the half bar
                Native.clearScene(1)
                Native.putNote(1, 0, 0, 0, 8, false); Native.putNote(1, 0, 8, 2, 2, true); Native.putNote(1, 0, 4, 4, 8, false); Native.putNote(1, 0, 2, 6, 1, false)
                Native.putNote(1, 0, 0, 0, 6, false)
                val n = Native.notes(1, 0)
                val lens = (0 until n.size / 5).map { "${n[it * 5]}:${n[it * 5 + 2]}" }.sorted().joinToString(",")
                Log.i("LoopDraft", "longnote count=${n.size / 5} lens=$lens in=${noteAt(n, 5, 0) >= 0},${noteAt(n, 6, 0) >= 0},${noteAt(n, 11, 4) >= 0}")
                state.scene = 1; state.pickTrack(1); state.rollMode = true; state.groovePicker = false; state.noteLen = 4
            }
            "shelf" -> refreshLibrary {
                // test option: a library instrument and a library kit, loaded from the SOUND screen
                val ins = state.library.firstOrNull { it.kind == "instrument" && it.name == "GT - Clean Chime" }
                val kit = state.library.firstOrNull { it.kind == "drumkit" && it.name == "DR - Trap 808 Sub" }
                state.pickTrack(2)
                if (ins != null) state.loadSound(ins)
                val a = "mode=${Native.getParam(P.SYN_MODE, 1).toInt()} pedals=${(0 until 6).joinToString(",") { readPedal(2, it).type.toString() }}"
                if (kit != null) state.loadSound(kit)
                Log.i("LoopDraft", "shelf $a kit=${Native.getParam(P.DRUM_ENGINE, 0).toInt()} pad0=${Native.padIsSynth(0)} kits=${state.library.count { it.kind == "drumkit" }} sounds=${state.library.count { it.kind == "instrument" }} msg=[${state.shelfMsg}]")
                state.shelfOpen = true; state.shelfFamily = "GUITAR"
                Native.saveIfDirty()
                state.rev++
            }
            "real" -> refreshLibrary {
                // test option: a real instrument and a real kit from the SOUND screen, a real drum on one pad, a computed synth
                // and back; then listen whether they sound, and load every recording there is once
                Native.stopTransport()
                val synth = state.synth
                state.takeStudio(synth)
                val first = realOn(synth)?.name
                Native.beginEdit(); Native.setParam(P.SYN_MODE, synth, 0f)
                val off = realOn(synth) == null
                state.library.firstOrNull { it.name == "Grand Piano - Pop" }?.let { state.loadSound(it) }
                state.library.firstOrNull { it.name == "Rock Kit" }?.let { state.loadSound(it) }
                Native.setPadSound(7, 54, false)
                val own = Native.ownPads()
                Thread {
                    var waited = 0
                    var loading = true
                    while (loading && waited < 30000) {      // the engine itself is asked, on the thread it belongs to
                        Thread.sleep(50); waited += 50
                        val ask = java.util.concurrent.FutureTask { Native.loadingSounds() }
                        runOnUiThread(ask); loading = ask.get()
                    }
                    Thread.sleep(400)
                    val wave = FloatArray(1)
                    runOnUiThread { wave[0] = Native.padWave(0, 32).maxOrNull() ?: 0f; Native.audition(synth) }
                    var loud = 0f
                    for (i in 1..30) { Thread.sleep(20); loud = maxOf(loud, Native.peak(0)) }
                    Log.i("LoopDraft", "real first=[$first] off=$off now=[${realOn(synth)?.name}] pads=$own bell=${Native.getParam(P.PAD_SOUND, 7).toInt()} loaded=${!loading} sound=${loud > 0.02f} kick=${wave[0] > 0.3f} waited=$waited")
                    Native.studioCheck()
                }.start()
                Native.saveIfDirty()
                state.rev++
            }
            "put" -> loadTechno {
                // test option: listen to a pattern of the database, then put it on the selected track of the open groove
                val pk = state.techno
                val want = pk?.patterns?.firstOrNull { it.genre == state.genre && it.drum == (state.track == 0) }
                val bytes = if (pk == null || want == null) null else pk.bytes(want.off, want.size)
                val heard = bytes != null && Native.previewMidi(bytes, state.track)
                val wasPreviewing = Native.previewing()
                val bars = if (bytes == null) 0 else Native.putMidi(state.scene, state.track, bytes)
                Log.i("LoopDraft", "put heard=$heard previewing=$wasPreviewing after=${Native.previewing()} bars=$bars fill=${Native.partFill(state.scene, state.track)}")
                Native.saveIfDirty()
                state.rev++
            }
        }
        if (intent?.getStringExtra("kit") != null) Native.saveIfDirty()   // the test restarts the app right away: keep what the option changed
        intent?.removeExtra("kit")
        if (jungleShot) { jungleShot = false; Native.loadJungleKit(); Native.writeBreakPattern(0); state.rev++ }
        if (fourShot) {                             // test option: four synth tracks with instruments and an FX chain
            fourShot = false
            Native.setActiveSynths(4); Native.applyInstrument(2, 6); Native.applyInstrument(3, 4)
            Native.setFxSlot(2, 0, 3, 0.7f, 0.5f, false); Native.setFxSlot(2, 1, 5, 0.6f, 0.3f, false); Native.setFxSlot(2, 2, 6, 0.5f, 0f, false)
            state.pickTrack(3); state.rev++
        }
        if (selfTest) runSelfTest()
    }

    /** kind: 0 = MIDI, 1 = WAV mix, 2 = one WAV per track. Renders off the main thread, then opens the share sheet. */
    private fun export(kind: Int) {
        if (state.exporting) return
        val song = state.songMode
        val scene = state.scene
        val base = "loopdraft_" + (if (song) "song" else "scene_" + SCENE_NAMES[scene])
        val dir = File(cacheDir, "exports").apply { mkdirs() }
        val tracks = 1 + Native.getParam(P.ACTIVE_SYNTHS, 0).toInt().coerceIn(2, 4)
        val stemNames = listOf("drums", "bass", "lead", "synth3", "synth4").take(tracks)
        Native.snapshotForExport()
        state.exporting = true
        state.exportMsg = if (kind == 0) "" else "Rendering..."
        Thread {
            val files = ArrayList<File>()
            var ok = true
            when (kind) {
                0 -> { val f = File(dir, "$base.mid"); ok = Native.exportMidi(f.absolutePath, song, scene); files.add(f) }
                1 -> { val f = File(dir, "$base.wav"); ok = Native.exportWav(f.absolutePath, song, scene, -1); files.add(f) }
                else -> stemNames.forEachIndexed { i, n ->
                    val f = File(dir, "${base}_$n.wav")
                    ok = Native.exportWav(f.absolutePath, song, scene, i) && ok
                    files.add(f)
                }
            }
            runOnUiThread {
                state.exporting = false
                state.exportMsg = if (ok) "" else "Export failed"
                if (ok) shareFiles(files, if (kind == 0) "audio/midi" else "audio/wav")
            }
        }.start()
    }

    private fun shareFiles(files: List<File>, mime: String) {
        val uris = ArrayList<Uri>()
        for (f in files) uris.add(FileProvider.getUriForFile(this, "$packageName.files", f))
        val intent = if (uris.size == 1) Intent(Intent.ACTION_SEND).putExtra(Intent.EXTRA_STREAM, uris[0])
        else Intent(Intent.ACTION_SEND_MULTIPLE).putParcelableArrayListExtra(Intent.EXTRA_STREAM, uris)
        intent.type = mime
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        startActivity(Intent.createChooser(intent, "Export"))
    }

    override fun onStop() {
        getSharedPreferences("loopdraft_skin", MODE_PRIVATE).edit().putInt("tab", state.tab).apply()
        Native.stop()   // stops the sound and saves the project
        super.onStop()
    }

    /** Plays the demo for a few seconds and writes what happens to the log. */
    private fun runSelfTest() {
        selfTest = false
        val handler = Handler(Looper.getMainLooper())
        // Change the tempo and save. The test then kills the app and checks the next start reports this tempo.
        Native.beginEdit(); Native.setParam(P.BPM, 0, 131f)
        Native.saveIfDirty()
        // Export: render scene A and the song's MIDI the way the Export buttons do, and check the share link can be made.
        Native.snapshotForExport()
        Thread {
            val dir = File(cacheDir, "exports").apply { mkdirs() }
            val mid = File(dir, "selftest.mid")
            val wav = File(dir, "selftest.wav")
            val okMid = Native.exportMidi(mid.absolutePath, true, 0) && mid.length() > 200
            val okWav = Native.exportWav(wav.absolutePath, false, 0, -1) && wav.length() > 200000
            val okShare = try { FileProvider.getUriForFile(this, "$packageName.files", wav).toString().startsWith("content://") } catch (e: Exception) { false }
            Log.i("LoopDraft", "selftest export midi=$okMid wav=$okWav share=$okShare")
        }.start()
        Native.play(0)
        var loudest = 0f
        // Sampled from its own thread: this checks the audio engine, whatever the screen is busy with while the app starts.
        Thread {
            for (i in 1..12) {
                Thread.sleep(400)
                loudest = maxOf(loudest, Native.peak(0), Native.peak(1))
                Log.i("LoopDraft", "selftest playing=${Native.isPlaying()} step=${Native.currentStep()} sound=${loudest > 0.01f}")
                Log.i("LoopDraft", "selftest audio: ${Native.info()}")
            }
        }.start()
    }
}
