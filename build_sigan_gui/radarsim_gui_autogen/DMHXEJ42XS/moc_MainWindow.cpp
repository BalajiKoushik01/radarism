/****************************************************************************
** Meta object code from reading C++ file 'MainWindow.h'
**
** Created by: The Qt Meta Object Compiler version 68 (Qt 6.6.2)
**
** WARNING! All changes made in this file will be lost!
*****************************************************************************/

#include "../../../gui/MainWindow.h"
#include <QtCore/qmetatype.h>

#if __has_include(<QtCore/qtmochelpers.h>)
#include <QtCore/qtmochelpers.h>
#else
QT_BEGIN_MOC_NAMESPACE
#endif


#include <memory>

#if !defined(Q_MOC_OUTPUT_REVISION)
#error "The header file 'MainWindow.h' doesn't include <QObject>."
#elif Q_MOC_OUTPUT_REVISION != 68
#error "This file was generated using the moc from 6.6.2. It"
#error "cannot be used with the include files from this version of Qt."
#error "(The moc has changed too much.)"
#endif

#ifndef Q_CONSTINIT
#define Q_CONSTINIT
#endif

QT_WARNING_PUSH
QT_WARNING_DISABLE_DEPRECATED
QT_WARNING_DISABLE_GCC("-Wuseless-cast")
namespace {

#ifdef QT_MOC_HAS_STRINGDATA
struct qt_meta_stringdata_CLASSMainWindowENDCLASS_t {};
constexpr auto qt_meta_stringdata_CLASSMainWindowENDCLASS = QtMocHelpers::stringData(
    "MainWindow",
    "requestRun",
    "",
    "RunRequest",
    "rq",
    "requestExport",
    "ExportRequest",
    "requestCpi",
    "CpiRequest",
    "requestMc",
    "McRequest",
    "requestCpiExport",
    "CpiExportRequest",
    "onGenerate",
    "onFinished",
    "PlotDataPtr",
    "data",
    "onFailed",
    "message",
    "onExport",
    "onExportDone",
    "onExportFailed",
    "onCpiProgress",
    "done",
    "total",
    "onCpiFinished",
    "radar::CpiResultPtr",
    "r",
    "onCellSelected",
    "row",
    "col",
    "onSavePreset",
    "onLoadPreset",
    "onCpiExport",
    "onMonteCarlo",
    "onAbout",
    "onMcFinished",
    "McResultPtr"
);
#else  // !QT_MOC_HAS_STRING_DATA
struct qt_meta_stringdata_CLASSMainWindowENDCLASS_t {
    uint offsetsAndSizes[76];
    char stringdata0[11];
    char stringdata1[11];
    char stringdata2[1];
    char stringdata3[11];
    char stringdata4[3];
    char stringdata5[14];
    char stringdata6[14];
    char stringdata7[11];
    char stringdata8[11];
    char stringdata9[10];
    char stringdata10[10];
    char stringdata11[17];
    char stringdata12[17];
    char stringdata13[11];
    char stringdata14[11];
    char stringdata15[12];
    char stringdata16[5];
    char stringdata17[9];
    char stringdata18[8];
    char stringdata19[9];
    char stringdata20[13];
    char stringdata21[15];
    char stringdata22[14];
    char stringdata23[5];
    char stringdata24[6];
    char stringdata25[14];
    char stringdata26[20];
    char stringdata27[2];
    char stringdata28[15];
    char stringdata29[4];
    char stringdata30[4];
    char stringdata31[13];
    char stringdata32[13];
    char stringdata33[12];
    char stringdata34[13];
    char stringdata35[8];
    char stringdata36[13];
    char stringdata37[12];
};
#define QT_MOC_LITERAL(ofs, len) \
    uint(sizeof(qt_meta_stringdata_CLASSMainWindowENDCLASS_t::offsetsAndSizes) + ofs), len 
Q_CONSTINIT static const qt_meta_stringdata_CLASSMainWindowENDCLASS_t qt_meta_stringdata_CLASSMainWindowENDCLASS = {
    {
        QT_MOC_LITERAL(0, 10),  // "MainWindow"
        QT_MOC_LITERAL(11, 10),  // "requestRun"
        QT_MOC_LITERAL(22, 0),  // ""
        QT_MOC_LITERAL(23, 10),  // "RunRequest"
        QT_MOC_LITERAL(34, 2),  // "rq"
        QT_MOC_LITERAL(37, 13),  // "requestExport"
        QT_MOC_LITERAL(51, 13),  // "ExportRequest"
        QT_MOC_LITERAL(65, 10),  // "requestCpi"
        QT_MOC_LITERAL(76, 10),  // "CpiRequest"
        QT_MOC_LITERAL(87, 9),  // "requestMc"
        QT_MOC_LITERAL(97, 9),  // "McRequest"
        QT_MOC_LITERAL(107, 16),  // "requestCpiExport"
        QT_MOC_LITERAL(124, 16),  // "CpiExportRequest"
        QT_MOC_LITERAL(141, 10),  // "onGenerate"
        QT_MOC_LITERAL(152, 10),  // "onFinished"
        QT_MOC_LITERAL(163, 11),  // "PlotDataPtr"
        QT_MOC_LITERAL(175, 4),  // "data"
        QT_MOC_LITERAL(180, 8),  // "onFailed"
        QT_MOC_LITERAL(189, 7),  // "message"
        QT_MOC_LITERAL(197, 8),  // "onExport"
        QT_MOC_LITERAL(206, 12),  // "onExportDone"
        QT_MOC_LITERAL(219, 14),  // "onExportFailed"
        QT_MOC_LITERAL(234, 13),  // "onCpiProgress"
        QT_MOC_LITERAL(248, 4),  // "done"
        QT_MOC_LITERAL(253, 5),  // "total"
        QT_MOC_LITERAL(259, 13),  // "onCpiFinished"
        QT_MOC_LITERAL(273, 19),  // "radar::CpiResultPtr"
        QT_MOC_LITERAL(293, 1),  // "r"
        QT_MOC_LITERAL(295, 14),  // "onCellSelected"
        QT_MOC_LITERAL(310, 3),  // "row"
        QT_MOC_LITERAL(314, 3),  // "col"
        QT_MOC_LITERAL(318, 12),  // "onSavePreset"
        QT_MOC_LITERAL(331, 12),  // "onLoadPreset"
        QT_MOC_LITERAL(344, 11),  // "onCpiExport"
        QT_MOC_LITERAL(356, 12),  // "onMonteCarlo"
        QT_MOC_LITERAL(369, 7),  // "onAbout"
        QT_MOC_LITERAL(377, 12),  // "onMcFinished"
        QT_MOC_LITERAL(390, 11)   // "McResultPtr"
    },
    "MainWindow",
    "requestRun",
    "",
    "RunRequest",
    "rq",
    "requestExport",
    "ExportRequest",
    "requestCpi",
    "CpiRequest",
    "requestMc",
    "McRequest",
    "requestCpiExport",
    "CpiExportRequest",
    "onGenerate",
    "onFinished",
    "PlotDataPtr",
    "data",
    "onFailed",
    "message",
    "onExport",
    "onExportDone",
    "onExportFailed",
    "onCpiProgress",
    "done",
    "total",
    "onCpiFinished",
    "radar::CpiResultPtr",
    "r",
    "onCellSelected",
    "row",
    "col",
    "onSavePreset",
    "onLoadPreset",
    "onCpiExport",
    "onMonteCarlo",
    "onAbout",
    "onMcFinished",
    "McResultPtr"
};
#undef QT_MOC_LITERAL
#endif // !QT_MOC_HAS_STRING_DATA
} // unnamed namespace

Q_CONSTINIT static const uint qt_meta_data_CLASSMainWindowENDCLASS[] = {

 // content:
      12,       // revision
       0,       // classname
       0,    0, // classinfo
      20,   14, // methods
       0,    0, // properties
       0,    0, // enums/sets
       0,    0, // constructors
       0,       // flags
       5,       // signalCount

 // signals: name, argc, parameters, tag, flags, initial metatype offsets
       1,    1,  134,    2, 0x06,    1 /* Public */,
       5,    1,  137,    2, 0x06,    3 /* Public */,
       7,    1,  140,    2, 0x06,    5 /* Public */,
       9,    1,  143,    2, 0x06,    7 /* Public */,
      11,    1,  146,    2, 0x06,    9 /* Public */,

 // slots: name, argc, parameters, tag, flags, initial metatype offsets
      13,    0,  149,    2, 0x08,   11 /* Private */,
      14,    1,  150,    2, 0x08,   12 /* Private */,
      17,    1,  153,    2, 0x08,   14 /* Private */,
      19,    0,  156,    2, 0x08,   16 /* Private */,
      20,    1,  157,    2, 0x08,   17 /* Private */,
      21,    1,  160,    2, 0x08,   19 /* Private */,
      22,    2,  163,    2, 0x08,   21 /* Private */,
      25,    1,  168,    2, 0x08,   24 /* Private */,
      28,    2,  171,    2, 0x08,   26 /* Private */,
      31,    0,  176,    2, 0x08,   29 /* Private */,
      32,    0,  177,    2, 0x08,   30 /* Private */,
      33,    0,  178,    2, 0x08,   31 /* Private */,
      34,    0,  179,    2, 0x08,   32 /* Private */,
      35,    0,  180,    2, 0x08,   33 /* Private */,
      36,    1,  181,    2, 0x08,   34 /* Private */,

 // signals: parameters
    QMetaType::Void, 0x80000000 | 3,    4,
    QMetaType::Void, 0x80000000 | 6,    4,
    QMetaType::Void, 0x80000000 | 8,    4,
    QMetaType::Void, 0x80000000 | 10,    4,
    QMetaType::Void, 0x80000000 | 12,    4,

 // slots: parameters
    QMetaType::Void,
    QMetaType::Void, 0x80000000 | 15,   16,
    QMetaType::Void, QMetaType::QString,   18,
    QMetaType::Void,
    QMetaType::Void, QMetaType::QString,   18,
    QMetaType::Void, QMetaType::QString,   18,
    QMetaType::Void, QMetaType::Int, QMetaType::Int,   23,   24,
    QMetaType::Void, 0x80000000 | 26,   27,
    QMetaType::Void, QMetaType::Int, QMetaType::Int,   29,   30,
    QMetaType::Void,
    QMetaType::Void,
    QMetaType::Void,
    QMetaType::Void,
    QMetaType::Void,
    QMetaType::Void, 0x80000000 | 37,   27,

       0        // eod
};

Q_CONSTINIT const QMetaObject MainWindow::staticMetaObject = { {
    QMetaObject::SuperData::link<QMainWindow::staticMetaObject>(),
    qt_meta_stringdata_CLASSMainWindowENDCLASS.offsetsAndSizes,
    qt_meta_data_CLASSMainWindowENDCLASS,
    qt_static_metacall,
    nullptr,
    qt_incomplete_metaTypeArray<qt_meta_stringdata_CLASSMainWindowENDCLASS_t,
        // Q_OBJECT / Q_GADGET
        QtPrivate::TypeAndForceComplete<MainWindow, std::true_type>,
        // method 'requestRun'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const RunRequest &, std::false_type>,
        // method 'requestExport'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const ExportRequest &, std::false_type>,
        // method 'requestCpi'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const CpiRequest &, std::false_type>,
        // method 'requestMc'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const McRequest &, std::false_type>,
        // method 'requestCpiExport'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const CpiExportRequest &, std::false_type>,
        // method 'onGenerate'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        // method 'onFinished'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<PlotDataPtr, std::false_type>,
        // method 'onFailed'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const QString &, std::false_type>,
        // method 'onExport'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        // method 'onExportDone'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const QString &, std::false_type>,
        // method 'onExportFailed'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const QString &, std::false_type>,
        // method 'onCpiProgress'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<int, std::false_type>,
        QtPrivate::TypeAndForceComplete<int, std::false_type>,
        // method 'onCpiFinished'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<radar::CpiResultPtr, std::false_type>,
        // method 'onCellSelected'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<int, std::false_type>,
        QtPrivate::TypeAndForceComplete<int, std::false_type>,
        // method 'onSavePreset'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        // method 'onLoadPreset'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        // method 'onCpiExport'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        // method 'onMonteCarlo'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        // method 'onAbout'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        // method 'onMcFinished'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<McResultPtr, std::false_type>
    >,
    nullptr
} };

void MainWindow::qt_static_metacall(QObject *_o, QMetaObject::Call _c, int _id, void **_a)
{
    if (_c == QMetaObject::InvokeMetaMethod) {
        auto *_t = static_cast<MainWindow *>(_o);
        (void)_t;
        switch (_id) {
        case 0: _t->requestRun((*reinterpret_cast< std::add_pointer_t<RunRequest>>(_a[1]))); break;
        case 1: _t->requestExport((*reinterpret_cast< std::add_pointer_t<ExportRequest>>(_a[1]))); break;
        case 2: _t->requestCpi((*reinterpret_cast< std::add_pointer_t<CpiRequest>>(_a[1]))); break;
        case 3: _t->requestMc((*reinterpret_cast< std::add_pointer_t<McRequest>>(_a[1]))); break;
        case 4: _t->requestCpiExport((*reinterpret_cast< std::add_pointer_t<CpiExportRequest>>(_a[1]))); break;
        case 5: _t->onGenerate(); break;
        case 6: _t->onFinished((*reinterpret_cast< std::add_pointer_t<PlotDataPtr>>(_a[1]))); break;
        case 7: _t->onFailed((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1]))); break;
        case 8: _t->onExport(); break;
        case 9: _t->onExportDone((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1]))); break;
        case 10: _t->onExportFailed((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1]))); break;
        case 11: _t->onCpiProgress((*reinterpret_cast< std::add_pointer_t<int>>(_a[1])),(*reinterpret_cast< std::add_pointer_t<int>>(_a[2]))); break;
        case 12: _t->onCpiFinished((*reinterpret_cast< std::add_pointer_t<radar::CpiResultPtr>>(_a[1]))); break;
        case 13: _t->onCellSelected((*reinterpret_cast< std::add_pointer_t<int>>(_a[1])),(*reinterpret_cast< std::add_pointer_t<int>>(_a[2]))); break;
        case 14: _t->onSavePreset(); break;
        case 15: _t->onLoadPreset(); break;
        case 16: _t->onCpiExport(); break;
        case 17: _t->onMonteCarlo(); break;
        case 18: _t->onAbout(); break;
        case 19: _t->onMcFinished((*reinterpret_cast< std::add_pointer_t<McResultPtr>>(_a[1]))); break;
        default: ;
        }
    } else if (_c == QMetaObject::RegisterMethodArgumentMetaType) {
        switch (_id) {
        default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
        case 0:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< RunRequest >(); break;
            }
            break;
        case 1:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< ExportRequest >(); break;
            }
            break;
        case 2:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< CpiRequest >(); break;
            }
            break;
        case 3:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< McRequest >(); break;
            }
            break;
        case 4:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< CpiExportRequest >(); break;
            }
            break;
        case 6:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< PlotDataPtr >(); break;
            }
            break;
        case 12:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< radar::CpiResultPtr >(); break;
            }
            break;
        case 19:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< McResultPtr >(); break;
            }
            break;
        }
    } else if (_c == QMetaObject::IndexOfMethod) {
        int *result = reinterpret_cast<int *>(_a[0]);
        {
            using _t = void (MainWindow::*)(const RunRequest & );
            if (_t _q_method = &MainWindow::requestRun; *reinterpret_cast<_t *>(_a[1]) == _q_method) {
                *result = 0;
                return;
            }
        }
        {
            using _t = void (MainWindow::*)(const ExportRequest & );
            if (_t _q_method = &MainWindow::requestExport; *reinterpret_cast<_t *>(_a[1]) == _q_method) {
                *result = 1;
                return;
            }
        }
        {
            using _t = void (MainWindow::*)(const CpiRequest & );
            if (_t _q_method = &MainWindow::requestCpi; *reinterpret_cast<_t *>(_a[1]) == _q_method) {
                *result = 2;
                return;
            }
        }
        {
            using _t = void (MainWindow::*)(const McRequest & );
            if (_t _q_method = &MainWindow::requestMc; *reinterpret_cast<_t *>(_a[1]) == _q_method) {
                *result = 3;
                return;
            }
        }
        {
            using _t = void (MainWindow::*)(const CpiExportRequest & );
            if (_t _q_method = &MainWindow::requestCpiExport; *reinterpret_cast<_t *>(_a[1]) == _q_method) {
                *result = 4;
                return;
            }
        }
    }
}

const QMetaObject *MainWindow::metaObject() const
{
    return QObject::d_ptr->metaObject ? QObject::d_ptr->dynamicMetaObject() : &staticMetaObject;
}

void *MainWindow::qt_metacast(const char *_clname)
{
    if (!_clname) return nullptr;
    if (!strcmp(_clname, qt_meta_stringdata_CLASSMainWindowENDCLASS.stringdata0))
        return static_cast<void*>(this);
    return QMainWindow::qt_metacast(_clname);
}

int MainWindow::qt_metacall(QMetaObject::Call _c, int _id, void **_a)
{
    _id = QMainWindow::qt_metacall(_c, _id, _a);
    if (_id < 0)
        return _id;
    if (_c == QMetaObject::InvokeMetaMethod) {
        if (_id < 20)
            qt_static_metacall(this, _c, _id, _a);
        _id -= 20;
    } else if (_c == QMetaObject::RegisterMethodArgumentMetaType) {
        if (_id < 20)
            qt_static_metacall(this, _c, _id, _a);
        _id -= 20;
    }
    return _id;
}

// SIGNAL 0
void MainWindow::requestRun(const RunRequest & _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 0, _a);
}

// SIGNAL 1
void MainWindow::requestExport(const ExportRequest & _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 1, _a);
}

// SIGNAL 2
void MainWindow::requestCpi(const CpiRequest & _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 2, _a);
}

// SIGNAL 3
void MainWindow::requestMc(const McRequest & _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 3, _a);
}

// SIGNAL 4
void MainWindow::requestCpiExport(const CpiExportRequest & _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 4, _a);
}
QT_WARNING_POP
