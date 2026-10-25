/****************************************************************************
** Meta object code from reading C++ file 'SimWorker.h'
**
** Created by: The Qt Meta Object Compiler version 68 (Qt 6.6.2)
**
** WARNING! All changes made in this file will be lost!
*****************************************************************************/

#include "../../../gui/SimWorker.h"
#include <QtCore/qmetatype.h>

#if __has_include(<QtCore/qtmochelpers.h>)
#include <QtCore/qtmochelpers.h>
#else
QT_BEGIN_MOC_NAMESPACE
#endif


#include <memory>

#if !defined(Q_MOC_OUTPUT_REVISION)
#error "The header file 'SimWorker.h' doesn't include <QObject>."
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
struct qt_meta_stringdata_CLASSSimWorkerENDCLASS_t {};
constexpr auto qt_meta_stringdata_CLASSSimWorkerENDCLASS = QtMocHelpers::stringData(
    "SimWorker",
    "finished",
    "",
    "PlotDataPtr",
    "data",
    "failed",
    "message",
    "exportDone",
    "exportFailed",
    "cpiFinished",
    "radar::CpiResultPtr",
    "cpiProgress",
    "done",
    "total",
    "mcFinished",
    "McResultPtr",
    "r",
    "run",
    "RunRequest",
    "rq",
    "exportData",
    "ExportRequest",
    "runCpi",
    "CpiRequest",
    "runMc",
    "McRequest",
    "exportCpi",
    "CpiExportRequest"
);
#else  // !QT_MOC_HAS_STRING_DATA
struct qt_meta_stringdata_CLASSSimWorkerENDCLASS_t {
    uint offsetsAndSizes[56];
    char stringdata0[10];
    char stringdata1[9];
    char stringdata2[1];
    char stringdata3[12];
    char stringdata4[5];
    char stringdata5[7];
    char stringdata6[8];
    char stringdata7[11];
    char stringdata8[13];
    char stringdata9[12];
    char stringdata10[20];
    char stringdata11[12];
    char stringdata12[5];
    char stringdata13[6];
    char stringdata14[11];
    char stringdata15[12];
    char stringdata16[2];
    char stringdata17[4];
    char stringdata18[11];
    char stringdata19[3];
    char stringdata20[11];
    char stringdata21[14];
    char stringdata22[7];
    char stringdata23[11];
    char stringdata24[6];
    char stringdata25[10];
    char stringdata26[10];
    char stringdata27[17];
};
#define QT_MOC_LITERAL(ofs, len) \
    uint(sizeof(qt_meta_stringdata_CLASSSimWorkerENDCLASS_t::offsetsAndSizes) + ofs), len 
Q_CONSTINIT static const qt_meta_stringdata_CLASSSimWorkerENDCLASS_t qt_meta_stringdata_CLASSSimWorkerENDCLASS = {
    {
        QT_MOC_LITERAL(0, 9),  // "SimWorker"
        QT_MOC_LITERAL(10, 8),  // "finished"
        QT_MOC_LITERAL(19, 0),  // ""
        QT_MOC_LITERAL(20, 11),  // "PlotDataPtr"
        QT_MOC_LITERAL(32, 4),  // "data"
        QT_MOC_LITERAL(37, 6),  // "failed"
        QT_MOC_LITERAL(44, 7),  // "message"
        QT_MOC_LITERAL(52, 10),  // "exportDone"
        QT_MOC_LITERAL(63, 12),  // "exportFailed"
        QT_MOC_LITERAL(76, 11),  // "cpiFinished"
        QT_MOC_LITERAL(88, 19),  // "radar::CpiResultPtr"
        QT_MOC_LITERAL(108, 11),  // "cpiProgress"
        QT_MOC_LITERAL(120, 4),  // "done"
        QT_MOC_LITERAL(125, 5),  // "total"
        QT_MOC_LITERAL(131, 10),  // "mcFinished"
        QT_MOC_LITERAL(142, 11),  // "McResultPtr"
        QT_MOC_LITERAL(154, 1),  // "r"
        QT_MOC_LITERAL(156, 3),  // "run"
        QT_MOC_LITERAL(160, 10),  // "RunRequest"
        QT_MOC_LITERAL(171, 2),  // "rq"
        QT_MOC_LITERAL(174, 10),  // "exportData"
        QT_MOC_LITERAL(185, 13),  // "ExportRequest"
        QT_MOC_LITERAL(199, 6),  // "runCpi"
        QT_MOC_LITERAL(206, 10),  // "CpiRequest"
        QT_MOC_LITERAL(217, 5),  // "runMc"
        QT_MOC_LITERAL(223, 9),  // "McRequest"
        QT_MOC_LITERAL(233, 9),  // "exportCpi"
        QT_MOC_LITERAL(243, 16)   // "CpiExportRequest"
    },
    "SimWorker",
    "finished",
    "",
    "PlotDataPtr",
    "data",
    "failed",
    "message",
    "exportDone",
    "exportFailed",
    "cpiFinished",
    "radar::CpiResultPtr",
    "cpiProgress",
    "done",
    "total",
    "mcFinished",
    "McResultPtr",
    "r",
    "run",
    "RunRequest",
    "rq",
    "exportData",
    "ExportRequest",
    "runCpi",
    "CpiRequest",
    "runMc",
    "McRequest",
    "exportCpi",
    "CpiExportRequest"
};
#undef QT_MOC_LITERAL
#endif // !QT_MOC_HAS_STRING_DATA
} // unnamed namespace

Q_CONSTINIT static const uint qt_meta_data_CLASSSimWorkerENDCLASS[] = {

 // content:
      12,       // revision
       0,       // classname
       0,    0, // classinfo
      12,   14, // methods
       0,    0, // properties
       0,    0, // enums/sets
       0,    0, // constructors
       0,       // flags
       7,       // signalCount

 // signals: name, argc, parameters, tag, flags, initial metatype offsets
       1,    1,   86,    2, 0x06,    1 /* Public */,
       5,    1,   89,    2, 0x06,    3 /* Public */,
       7,    1,   92,    2, 0x06,    5 /* Public */,
       8,    1,   95,    2, 0x06,    7 /* Public */,
       9,    1,   98,    2, 0x06,    9 /* Public */,
      11,    2,  101,    2, 0x06,   11 /* Public */,
      14,    1,  106,    2, 0x06,   14 /* Public */,

 // slots: name, argc, parameters, tag, flags, initial metatype offsets
      17,    1,  109,    2, 0x0a,   16 /* Public */,
      20,    1,  112,    2, 0x0a,   18 /* Public */,
      22,    1,  115,    2, 0x0a,   20 /* Public */,
      24,    1,  118,    2, 0x0a,   22 /* Public */,
      26,    1,  121,    2, 0x0a,   24 /* Public */,

 // signals: parameters
    QMetaType::Void, 0x80000000 | 3,    4,
    QMetaType::Void, QMetaType::QString,    6,
    QMetaType::Void, QMetaType::QString,    6,
    QMetaType::Void, QMetaType::QString,    6,
    QMetaType::Void, 0x80000000 | 10,    4,
    QMetaType::Void, QMetaType::Int, QMetaType::Int,   12,   13,
    QMetaType::Void, 0x80000000 | 15,   16,

 // slots: parameters
    QMetaType::Void, 0x80000000 | 18,   19,
    QMetaType::Void, 0x80000000 | 21,   19,
    QMetaType::Void, 0x80000000 | 23,   19,
    QMetaType::Void, 0x80000000 | 25,   19,
    QMetaType::Void, 0x80000000 | 27,   19,

       0        // eod
};

Q_CONSTINIT const QMetaObject SimWorker::staticMetaObject = { {
    QMetaObject::SuperData::link<QObject::staticMetaObject>(),
    qt_meta_stringdata_CLASSSimWorkerENDCLASS.offsetsAndSizes,
    qt_meta_data_CLASSSimWorkerENDCLASS,
    qt_static_metacall,
    nullptr,
    qt_incomplete_metaTypeArray<qt_meta_stringdata_CLASSSimWorkerENDCLASS_t,
        // Q_OBJECT / Q_GADGET
        QtPrivate::TypeAndForceComplete<SimWorker, std::true_type>,
        // method 'finished'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<PlotDataPtr, std::false_type>,
        // method 'failed'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const QString &, std::false_type>,
        // method 'exportDone'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const QString &, std::false_type>,
        // method 'exportFailed'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const QString &, std::false_type>,
        // method 'cpiFinished'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<radar::CpiResultPtr, std::false_type>,
        // method 'cpiProgress'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<int, std::false_type>,
        QtPrivate::TypeAndForceComplete<int, std::false_type>,
        // method 'mcFinished'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<McResultPtr, std::false_type>,
        // method 'run'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const RunRequest &, std::false_type>,
        // method 'exportData'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const ExportRequest &, std::false_type>,
        // method 'runCpi'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const CpiRequest &, std::false_type>,
        // method 'runMc'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const McRequest &, std::false_type>,
        // method 'exportCpi'
        QtPrivate::TypeAndForceComplete<void, std::false_type>,
        QtPrivate::TypeAndForceComplete<const CpiExportRequest &, std::false_type>
    >,
    nullptr
} };

void SimWorker::qt_static_metacall(QObject *_o, QMetaObject::Call _c, int _id, void **_a)
{
    if (_c == QMetaObject::InvokeMetaMethod) {
        auto *_t = static_cast<SimWorker *>(_o);
        (void)_t;
        switch (_id) {
        case 0: _t->finished((*reinterpret_cast< std::add_pointer_t<PlotDataPtr>>(_a[1]))); break;
        case 1: _t->failed((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1]))); break;
        case 2: _t->exportDone((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1]))); break;
        case 3: _t->exportFailed((*reinterpret_cast< std::add_pointer_t<QString>>(_a[1]))); break;
        case 4: _t->cpiFinished((*reinterpret_cast< std::add_pointer_t<radar::CpiResultPtr>>(_a[1]))); break;
        case 5: _t->cpiProgress((*reinterpret_cast< std::add_pointer_t<int>>(_a[1])),(*reinterpret_cast< std::add_pointer_t<int>>(_a[2]))); break;
        case 6: _t->mcFinished((*reinterpret_cast< std::add_pointer_t<McResultPtr>>(_a[1]))); break;
        case 7: _t->run((*reinterpret_cast< std::add_pointer_t<RunRequest>>(_a[1]))); break;
        case 8: _t->exportData((*reinterpret_cast< std::add_pointer_t<ExportRequest>>(_a[1]))); break;
        case 9: _t->runCpi((*reinterpret_cast< std::add_pointer_t<CpiRequest>>(_a[1]))); break;
        case 10: _t->runMc((*reinterpret_cast< std::add_pointer_t<McRequest>>(_a[1]))); break;
        case 11: _t->exportCpi((*reinterpret_cast< std::add_pointer_t<CpiExportRequest>>(_a[1]))); break;
        default: ;
        }
    } else if (_c == QMetaObject::RegisterMethodArgumentMetaType) {
        switch (_id) {
        default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
        case 0:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< PlotDataPtr >(); break;
            }
            break;
        case 4:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< radar::CpiResultPtr >(); break;
            }
            break;
        case 6:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< McResultPtr >(); break;
            }
            break;
        case 7:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< RunRequest >(); break;
            }
            break;
        case 8:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< ExportRequest >(); break;
            }
            break;
        case 9:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< CpiRequest >(); break;
            }
            break;
        case 10:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< McRequest >(); break;
            }
            break;
        case 11:
            switch (*reinterpret_cast<int*>(_a[1])) {
            default: *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType(); break;
            case 0:
                *reinterpret_cast<QMetaType *>(_a[0]) = QMetaType::fromType< CpiExportRequest >(); break;
            }
            break;
        }
    } else if (_c == QMetaObject::IndexOfMethod) {
        int *result = reinterpret_cast<int *>(_a[0]);
        {
            using _t = void (SimWorker::*)(PlotDataPtr );
            if (_t _q_method = &SimWorker::finished; *reinterpret_cast<_t *>(_a[1]) == _q_method) {
                *result = 0;
                return;
            }
        }
        {
            using _t = void (SimWorker::*)(const QString & );
            if (_t _q_method = &SimWorker::failed; *reinterpret_cast<_t *>(_a[1]) == _q_method) {
                *result = 1;
                return;
            }
        }
        {
            using _t = void (SimWorker::*)(const QString & );
            if (_t _q_method = &SimWorker::exportDone; *reinterpret_cast<_t *>(_a[1]) == _q_method) {
                *result = 2;
                return;
            }
        }
        {
            using _t = void (SimWorker::*)(const QString & );
            if (_t _q_method = &SimWorker::exportFailed; *reinterpret_cast<_t *>(_a[1]) == _q_method) {
                *result = 3;
                return;
            }
        }
        {
            using _t = void (SimWorker::*)(radar::CpiResultPtr );
            if (_t _q_method = &SimWorker::cpiFinished; *reinterpret_cast<_t *>(_a[1]) == _q_method) {
                *result = 4;
                return;
            }
        }
        {
            using _t = void (SimWorker::*)(int , int );
            if (_t _q_method = &SimWorker::cpiProgress; *reinterpret_cast<_t *>(_a[1]) == _q_method) {
                *result = 5;
                return;
            }
        }
        {
            using _t = void (SimWorker::*)(McResultPtr );
            if (_t _q_method = &SimWorker::mcFinished; *reinterpret_cast<_t *>(_a[1]) == _q_method) {
                *result = 6;
                return;
            }
        }
    }
}

const QMetaObject *SimWorker::metaObject() const
{
    return QObject::d_ptr->metaObject ? QObject::d_ptr->dynamicMetaObject() : &staticMetaObject;
}

void *SimWorker::qt_metacast(const char *_clname)
{
    if (!_clname) return nullptr;
    if (!strcmp(_clname, qt_meta_stringdata_CLASSSimWorkerENDCLASS.stringdata0))
        return static_cast<void*>(this);
    return QObject::qt_metacast(_clname);
}

int SimWorker::qt_metacall(QMetaObject::Call _c, int _id, void **_a)
{
    _id = QObject::qt_metacall(_c, _id, _a);
    if (_id < 0)
        return _id;
    if (_c == QMetaObject::InvokeMetaMethod) {
        if (_id < 12)
            qt_static_metacall(this, _c, _id, _a);
        _id -= 12;
    } else if (_c == QMetaObject::RegisterMethodArgumentMetaType) {
        if (_id < 12)
            qt_static_metacall(this, _c, _id, _a);
        _id -= 12;
    }
    return _id;
}

// SIGNAL 0
void SimWorker::finished(PlotDataPtr _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 0, _a);
}

// SIGNAL 1
void SimWorker::failed(const QString & _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 1, _a);
}

// SIGNAL 2
void SimWorker::exportDone(const QString & _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 2, _a);
}

// SIGNAL 3
void SimWorker::exportFailed(const QString & _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 3, _a);
}

// SIGNAL 4
void SimWorker::cpiFinished(radar::CpiResultPtr _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 4, _a);
}

// SIGNAL 5
void SimWorker::cpiProgress(int _t1, int _t2)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))), const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t2))) };
    QMetaObject::activate(this, &staticMetaObject, 5, _a);
}

// SIGNAL 6
void SimWorker::mcFinished(McResultPtr _t1)
{
    void *_a[] = { nullptr, const_cast<void*>(reinterpret_cast<const void*>(std::addressof(_t1))) };
    QMetaObject::activate(this, &staticMetaObject, 6, _a);
}
QT_WARNING_POP
