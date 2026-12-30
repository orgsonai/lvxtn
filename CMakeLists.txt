cmake_minimum_required(VERSION 3.22)
project(lvxtn VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 OpenGL DBus ShaderTools LinguistTools Test)
find_package(PkgConfig REQUIRED)
find_package(ZLIB REQUIRED) # ZIP・CBZ の中を読む
# 2.6 = mpv 0.42。DVD メニューの操作（discnav）に必要
pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv>=2.6)
# NAS（smb）を直接読む。無ければ、つないであるフォルダの側から読む
pkg_check_modules(SMB IMPORTED_TARGET smbclient)

qt_standard_project_setup(REQUIRES 6.8)

# デスクトップがアプリを見分ける名前。.desktop・アイコン・D-Bus で同じものを使う
set(LVXTN_APP_ID com.zerotoship.lvxtn)

# 画面なしでテストできる部分
qt_add_library(lvxtn_core STATIC
    src/core/Actions.cpp src/core/Actions.h
    src/core/SongCut.cpp src/core/SongCut.h
    src/core/SongJoin.cpp src/core/SongJoin.h
    src/core/Apng.cpp src/core/Apng.h
    src/core/Book.cpp src/core/Book.h
    src/core/Cue.cpp src/core/Cue.h
    src/core/CubeLut.cpp src/core/CubeLut.h
    src/core/EncodePlan.cpp src/core/EncodePlan.h
    src/core/Exif.cpp src/core/Exif.h
    src/core/Loudness.cpp src/core/Loudness.h
    src/core/Lyrics.cpp src/core/Lyrics.h
    src/core/M3u.cpp src/core/M3u.h
    src/core/MediaInfo.cpp src/core/MediaInfo.h
    src/core/Midi.cpp src/core/Midi.h
    src/core/MediaKind.cpp src/core/MediaKind.h
    src/core/PlaybackPolicy.cpp src/core/PlaybackPolicy.h
    src/core/Power.cpp src/core/Power.h
    src/core/ReadAhead.cpp src/core/ReadAhead.h
    src/core/Relocate.cpp src/core/Relocate.h
    src/core/Remote.cpp src/core/Remote.h
    src/core/ScreenProfile.cpp src/core/ScreenProfile.h
    src/core/SectionSearch.cpp src/core/SectionSearch.h
    src/core/Sections.cpp src/core/Sections.h
    src/core/Shuffle.cpp src/core/Shuffle.h
    src/core/Spread.cpp src/core/Spread.h
    src/core/UpscalePlan.cpp src/core/UpscalePlan.h
    src/core/Spectrum.cpp src/core/Spectrum.h
    src/core/SplitTree.cpp src/core/SplitTree.h
    src/core/ViewTransform.cpp src/core/ViewTransform.h
    src/app/ColorBook.cpp src/app/ColorBook.h
    src/app/ColorState.cpp src/app/ColorState.h src/app/ColorTone.h
    src/app/EffectDeck.cpp src/app/EffectDeck.h
    src/app/Encoder.cpp src/app/Encoder.h
    src/app/FolderModel.cpp src/app/FolderModel.h
    src/app/ImageState.cpp src/app/ImageState.h
    src/app/Enhancer.cpp src/app/Enhancer.h
    src/app/Equalizer.cpp src/app/Equalizer.h
    src/app/SongLibrary.cpp src/app/SongLibrary.h
    src/app/LyricMaker.cpp src/app/LyricMaker.h
    src/app/PhotoFile.cpp src/app/PhotoFile.h
    src/app/PhotoBatch.cpp src/app/PhotoBatch.h
    src/app/PhotoEdit.cpp src/app/PhotoEdit.h
    src/app/PhotoEditor.cpp src/app/PhotoEditor.h
    src/app/PictureCache.cpp src/app/PictureCache.h
    src/app/PlaylistModel.cpp src/app/PlaylistModel.h
    src/app/Languages.cpp src/app/Languages.h
    src/app/MidiRenderer.cpp src/app/MidiRenderer.h
    src/app/Preferences.cpp src/app/Preferences.h
    src/app/Rhythm.cpp src/app/Rhythm.h
    src/app/SectionBook.cpp src/app/SectionBook.h
    src/app/Session.cpp src/app/Session.h
    src/app/SongDetails.cpp src/app/SongDetails.h
    src/app/SongEditor.cpp src/app/SongEditor.h
    src/app/SongJoiner.cpp src/app/SongJoiner.h
    src/app/TaskPool.cpp src/app/TaskPool.h
    src/app/Thumbnailer.cpp src/app/Thumbnailer.h
    src/app/TrackCache.cpp src/app/TrackCache.h
    src/app/Leveler.cpp src/app/Leveler.h
    src/app/WatchLog.cpp src/app/WatchLog.h
)
target_include_directories(lvxtn_core PUBLIC src/core src/app src/enhance)
target_compile_definitions(lvxtn_core PRIVATE LVXTN_MODELS="${CMAKE_CURRENT_SOURCE_DIR}/src/enhance/models")
target_link_libraries(lvxtn_core PUBLIC Qt6::Core Qt6::Gui PRIVATE ZLIB::ZLIB)

qt_add_executable(lvxtn src/main.cpp)
set_source_files_properties(src/ui/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(lvxtn
    URI Lvxtn
    SOURCES
        src/player/MpvCore.cpp src/player/MpvCore.h
        src/player/MpvPlayer.cpp src/player/MpvPlayer.h
        src/player/MpvVideoItem.cpp src/player/MpvVideoItem.h
        src/player/AnimatedPicture.cpp src/player/AnimatedPicture.h
        src/player/BetterProvider.h
        src/player/WaveView.cpp src/player/WaveView.h
        src/player/JoinWaves.cpp src/player/JoinWaves.h
        src/player/ThumbProvider.cpp src/player/ThumbProvider.h
        src/player/PhotoCanvas.cpp src/player/PhotoCanvas.h
        src/player/PictureProvider.cpp src/player/PictureProvider.h
        src/player/Snapshot.cpp src/player/Snapshot.h
        src/player/SmbStream.cpp src/player/SmbStream.h
        src/desktop/Awake.cpp src/desktop/Awake.h
        src/desktop/Mpris.cpp src/desktop/Mpris.h
        src/desktop/OneWindow.cpp src/desktop/OneWindow.h
        src/desktop/TabCarrier.cpp src/desktop/TabCarrier.h
        src/desktop/WindowPlace.cpp src/desktop/WindowPlace.h
        src/desktop/Shares.cpp src/desktop/Shares.h
        src/desktop/NasLogin.cpp src/desktop/NasLogin.h
    QML_FILES
        src/ui/Main.qml src/ui/TabStrip.qml src/ui/FolderPane.qml src/ui/VideoView.qml src/ui/ImageView.qml
        src/ui/PlaylistView.qml src/ui/SongView.qml src/ui/EffectView.qml src/ui/EffectPanel.qml src/ui/TracksPanel.qml src/ui/SectionsPanel.qml
        src/ui/ColorPanel.qml src/ui/EditPanel.qml src/ui/AddToListMenu.qml src/ui/ScreenMenu.qml src/ui/PhotoBatchView.qml src/ui/LibraryPane.qml src/ui/LyricMakerView.qml src/ui/LyricTracer.qml src/ui/SongEditView.qml src/ui/SongBatchView.qml src/ui/SongJoinView.qml src/ui/Note.qml src/ui/Amount.qml src/ui/PaneHeading.qml src/ui/TimeField.qml src/ui/ColorLayer.qml src/ui/ScreenLayer.qml src/ui/AdjustRow.qml src/ui/AskStrip.qml src/ui/ColorRows.qml src/ui/EncodePanel.qml src/ui/SettingsView.qml src/ui/SoundPanel.qml src/ui/KeyCapture.qml src/ui/ControlBar.qml src/ui/SeekBar.qml
        src/ui/FlatButton.qml src/ui/CheckRow.qml src/ui/Choice.qml src/ui/KindIcon.qml src/ui/Field.qml
        src/ui/ViewActions.qml src/ui/InputArea.qml src/ui/Flash.qml src/ui/Placer.qml src/ui/Grip.qml src/ui/ListBar.qml src/ui/PlaceLine.qml src/ui/ApartWindow.qml
        src/ui/PaneTabs.qml src/ui/QueuePane.qml src/ui/ModeRow.qml src/ui/PlaceBox.qml src/ui/LoginStrip.qml
        src/ui/Theme.qml
)
qt_add_shaders(lvxtn shaders PREFIX /qt/qml/Lvxtn FILES src/shaders/color.frag src/shaders/lut.frag src/shaders/upscale.frag)
# 音楽のタブに流す映像。1 つが 1 ファイルで、名前は src/app/EffectDeck.cpp の表と合わせる
file(GLOB LVXTN_EFFECTS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS src/shaders/effects/*.frag)
qt_add_shaders(lvxtn effects PREFIX /qt/qml/Lvxtn FILES ${LVXTN_EFFECTS})
# 動画の高画質化。配布元のファイルのまま持ち、使う時に一時置き場へ出して libmpv に渡す
file(GLOB LVXTN_MPV_SHADERS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS src/shaders/mpv/*.glsl)
qt_add_resources(lvxtn mpv_shaders PREFIX /mpv BASE src/shaders/mpv FILES ${LVXTN_MPV_SHADERS})
# 元の文は日本語。文を変えたら cmake --build build --target update_translations で一覧に足し、訳を書く。
# 言語を足す時は src/app/Languages.cpp の表にも足す。訳の無い文は英語で出る
qt_add_translations(lvxtn
    SOURCE_TARGETS lvxtn lvxtn_core
    TS_FILES src/i18n/lvxtn_en.ts src/i18n/lvxtn_zh_CN.ts src/i18n/lvxtn_zh_TW.ts src/i18n/lvxtn_ko.ts src/i18n/lvxtn_es.ts src/i18n/lvxtn_pt_BR.ts src/i18n/lvxtn_fr.ts src/i18n/lvxtn_de.ts src/i18n/lvxtn_it.ts src/i18n/lvxtn_ru.ts src/i18n/lvxtn_id.ts
    RESOURCE_PREFIX /i18n
    LUPDATE_OPTIONS -source-language ja -locations none -no-obsolete
)
target_include_directories(lvxtn PRIVATE src/player src/desktop)
# Wayland で窓の場所を戻すには、Qt の中だけの部品が要る。無ければ、大きさだけを戻す
if(Qt6_VERSION VERSION_GREATER_EQUAL 6.12)
    set(QT_NO_PRIVATE_MODULE_WARNING ON)
    find_package(Qt6 QUIET OPTIONAL_COMPONENTS GuiPrivate)
    if(TARGET Qt6::GuiPrivate)
        target_link_libraries(lvxtn PRIVATE Qt6::GuiPrivate)
        target_compile_definitions(lvxtn PRIVATE LVXTN_PLACE_SESSION)
    endif()
endif()
target_compile_definitions(lvxtn PRIVATE LVXTN_VERSION="${PROJECT_VERSION}" LVXTN_APP_ID="${LVXTN_APP_ID}")
target_link_libraries(lvxtn PRIVATE
    lvxtn_core Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::OpenGL Qt6::DBus PkgConfig::MPV)
if(SMB_FOUND)
    target_link_libraries(lvxtn PRIVATE PkgConfig::SMB)
    target_compile_definitions(lvxtn PRIVATE LVXTN_SMB)
endif()
install(TARGETS lvxtn)

# 画像の AI。ncnn（Vulkan 付き）がある時だけ作る。無くても、ほかの機能は変わらない
option(LVXTN_AI "画像を AI で細かく描き直す道具も作る（ncnn が要る）" ON)
if(LVXTN_AI)
    find_package(ncnn QUIET)
endif()
if(TARGET ncnn AND NCNN_VULKAN)
    add_executable(lvxtn-enhance src/enhance/main.cpp src/enhance/Wire.h)
    target_link_libraries(lvxtn-enhance PRIVATE ncnn)
    install(TARGETS lvxtn-enhance)
    install(DIRECTORY src/enhance/models DESTINATION share/lvxtn)
    message(STATUS "画像の AI: 入れる（ncnn ${NCNN_VERSION}）")
else()
    message(STATUS "画像の AI: 入れない（Vulkan の使える ncnn が見つからない）")
endif()

enable_testing()
foreach(name Actions Book ColorBook ColorState CubeLut Cue EffectDeck EncodePlan Enhancer Equalizer Exif Folder ImageState Leveler Library Loudness Languages LyricMaker Lyrics Midi Photo PhotoBatch PictureCache PlaybackPolicy Playlist Preferences ReadAhead Relocate Remote Rhythm ScreenProfile SectionBook Sections Session Shuffle SongCut SongDetails SongEditor SongJoin SongJoiner SongLibrary SplitTree Spread Thumbnailer UpscalePlan ViewTransform WatchLog)
    qt_add_executable(tst_${name} tests/tst_${name}.cpp)
    target_link_libraries(tst_${name} PRIVATE lvxtn_core Qt6::Test)
    add_test(NAME ${name} COMMAND tst_${name})
endforeach()
add_executable(fake_enhance tests/fake_enhance.cpp)
target_include_directories(fake_enhance PRIVATE src/enhance)
add_dependencies(tst_Enhancer fake_enhance)
target_compile_definitions(tst_Enhancer PRIVATE FAKE="$<TARGET_FILE:fake_enhance>")
target_compile_definitions(tst_Languages PRIVATE I18N="${CMAKE_CURRENT_SOURCE_DIR}/src/i18n")
target_compile_definitions(tst_EffectDeck PRIVATE EFFECTS="${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/effects")
target_compile_definitions(tst_UpscalePlan PRIVATE SHADERS="${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/mpv")
qt_add_executable(tst_AnimatedPicture tests/tst_AnimatedPicture.cpp src/player/AnimatedPicture.cpp src/player/AnimatedPicture.h)
target_include_directories(tst_AnimatedPicture PRIVATE src/player)
target_link_libraries(tst_AnimatedPicture PRIVATE lvxtn_core Qt6::Quick Qt6::Test)
add_test(NAME AnimatedPicture COMMAND tst_AnimatedPicture)
qt_add_executable(tst_Opens tests/tst_Opens.cpp)
target_link_libraries(tst_Opens PRIVATE Qt6::Test)
target_compile_definitions(tst_Opens PRIVATE APP="$<TARGET_FILE:lvxtn>")
add_dependencies(tst_Opens lvxtn)
add_test(NAME Opens COMMAND tst_Opens)
set_tests_properties(AnimatedPicture Photo PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# デスクトップへの登録。アイコンは 3 案から選ぶまで、仮に a を使う
include(GNUInstallDirs)
install(TARGETS lvxtn RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/${LVXTN_APP_ID}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/${LVXTN_APP_ID}.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES packaging/icons/a.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps RENAME ${LVXTN_APP_ID}.svg)
