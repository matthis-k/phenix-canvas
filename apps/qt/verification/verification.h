#pragma once
// Checks that drive the finished app: real windows, real input, real files.
#include <QScopeGuard>
#include "canvas_item.h"
#include "media_frame_runtime.h"
#include "canvas_shell.h"
#include "textured_mesh_item.h"
#include "construction_icon_provider.h"
#include "system_appearance.h"
#include <QQuickStyle>
#include <QQmlEngine>
#include <QIcon>
#include <QJsonArray>
#include <QQmlError>
#include <QQmlExpression>
#include <QLibraryInfo>
#include <cstdio>
#include <QEventLoop>
#include <QTimer>
#include <QtMath>
#include <QPdfWriter>
#include <QMouseEvent>
#include <QClipboard>
#include <QMimeData>
#include <QAccessible>
#include <qpa/qwindowsysteminterface.h>
#include <initializer_list>
#include <vector>

// Own settings in `dir`, with something of every kind in the sidebar.
void useScratchSettings(const QString &dir);
// One command line run. Every check starts its own app and returns an exit
// code, so that they can run side by side.
struct Verification {
    const QStringList &args;
    SystemAppearance &appearance;
    const QString artifacts;
    int graphiteProbe();
    int frames();
    int radialContrast();
    int curveChain();
    int constructionVariants();
    int pdfImport();
    int presenters();
    int penContext();
    int acceptShape();
    int paletteDrawing();
    int rotationSweep();
    int pageSwipe();
};
// Checks that share one started shell.
struct ShellTest : Verification {
    ShellTest(const Verification &run,QTemporaryDir &files,QQmlApplicationEngine &app,QQuickWindow *shell,CanvasItem *surface):
        Verification(run),dir(files),engine(app),window(shell),canvas(surface){}
    QTemporaryDir &dir;
    QQmlApplicationEngine &engine;
    QQuickWindow *window;
    CanvasItem *canvas;
    // Let animations and the render loop finish; processing events alone
    // does not advance transitions.
    static void settle();
    bool capture(const QString &name);
    QObject *findUi(const char *name)const;
    bool invoke(const char *name,const char *method);
    bool visible(const char *name)const;
    int framesIndex();
    int frameLayers();
    int appearancePanel();
    int sidebar();
    int tabletUx();
    int menus();
    int icons();
    int notebook();
    int palettesPanel();
    int paper();
    int liveViewports();
    int states();
};
void diagnostics(QtMsgType type,const QMessageLogContext &,const QString &message);
bool accumulationProbe();
bool compareContactScenes(const QString &dir);
