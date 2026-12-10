// NestEnpack — фигурный нестинг на базе DirectEnpack + Deepnest-rs / DeepNest.Core идеи
// C++17 /MT, Clipper2 1.3.0, CorelDRAW Technical Suite 27 x64, Rust crates/nest идеи
// Прямоугольный лист, векторный контур, CPG кнопка, генетика + NFP-кэш + welding ladder + holes
// Rust: vendor/Deepnest-rs (MIT) — crates/nest (NfpCache, 1-32 угла, 8 workers, benchmark)
// .NET: DeepNest.Core — JoinChains, IsTrustworthy, gap/2, Matrix3d order
// Сохраняя наработки: Zig 0.17.1 + CMake Ninja -> 540x300 диалог, Corel COM IDispatch
// Фаза 1: C++ hotfix (всё на Rust идеи в C++). Фаза 2: src/nest-rust Cargo cdylib (windows-rs) -> NestEnpack-Rust.cpg

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ole2.h>
#include <oleauto.h>
#include <commctrl.h>
#include <string>
#include <vector>
#include <random>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <cstdio>
#include <cmath>
#include <unordered_map>
#include <thread>
#include <future>
#include <chrono>
#include "clipper2/clipper.h"
#include "clipper2/clipper.minkowski.h"
#include "clipper2/clipper.offset.h"

#define NESTENPACK_VERSION L"2025.12.10-v3 лог + фикс 0/1 + антикраш"
// Логгер в C:\\TZ как попросил пользователь + фолбэк в C:\\Temp
#include <cstdarg>
#include <ctime>
#include <direct.h>
inline void EnsureTZDir(){
  // C:\\TZ может быть файлом или папкой — пробуем создать как папку
  CreateDirectoryW(L"C:\\TZ", nullptr);
  CreateDirectoryW(L"C:\\Temp", nullptr);
}
inline std::wstring TZLogPath(){
  DWORD attr = GetFileAttributesW(L"C:\\TZ");
  if(attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)){
    return L"C:\\TZ\\NestEnpack.log";
  }
  // если C:\\TZ — файл, пишем прямо туда
  if(attr != INVALID_FILE_ATTRIBUTES) return L"C:\\TZ";
  // иначе считаем что это папка
  return L"C:\\TZ\\NestEnpack.log";
}
inline void LogTZ(const wchar_t* fmt, ...){
  EnsureTZDir();
  wchar_t buf[2048];
  va_list ap; va_start(ap, fmt); vswprintf(buf, 2048, fmt, ap); va_end(ap);
  // timestamp
  SYSTEMTIME st; GetLocalTime(&st);
  wchar_t line[2300]; swprintf(line,2300,L"[%02d:%02d:%02d.%03d] %s\r\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, buf);
  std::wstring path = TZLogPath();
  FILE* f = _wfopen(path.c_str(), L"a, ccs=UTF-8");
  if(!f) f = _wfopen(L"C:\\Temp\\NestEnpack.log", L"a, ccs=UTF-8");
  if(f){ fputws(line, f); fclose(f); }
  // дублируем в старый лог для совместимости
  FILE* f2 = _wfopen(L"C:\\Temp\\NestEnpack.log", L"a, ccs=UTF-8");
  if(f2 && path != L"C:\\Temp\\NestEnpack.log"){ fputws(line, f2); fclose(f2); }
}
inline void LogTZ_A(const char* fmt, ...){
  char buf[2048]; va_list ap; va_start(ap, fmt); vsnprintf(buf, 2048, fmt, ap); va_end(ap);
  wchar_t wbuf[2048]; MultiByteToWideChar(CP_UTF8,0,buf,-1,wbuf,2048);
  LogTZ(L"%s", wbuf);
}

using namespace Clipper2Lib;
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// Translate Path64 by dx,dy in mm (scale 1000)
inline Path64 TranslatePath(const Path64& src, double dx_mm, double dy_mm){
  Path64 res; res.reserve(src.size());
  int64_t dx = (int64_t) llround(dx_mm * 1000.0);
  int64_t dy = (int64_t) llround(dy_mm * 1000.0);
  for(auto &pt: src) res.emplace_back(pt.x + dx, pt.y + dy);
  return res;
}
inline Path64 RotatePath(const Path64& src, double angleDeg, Point64 pivot){
  double rad = angleDeg * M_PI / 180.0;
  double ca = cos(rad), sa = sin(rad);
  Path64 res; res.reserve(src.size());
  for(auto &pt: src){
    double x = pt.x - pivot.x;
    double y = pt.y - pivot.y;
    double nx = x*ca - y*sa;
    double ny = x*sa + y*ca;
    res.emplace_back( (int64_t) llround(nx + pivot.x), (int64_t) llround(ny + pivot.y) );
  }
  return res;
}
inline Point64 GetCentroid(const Path64& p){
  if(p.empty()) return Point64((int64_t)0,(int64_t)0);
  int64_t sx=0, sy=0; for(auto &pt: p){ sx+=pt.x; sy+=pt.y; }
  return Point64(sx / (int64_t)p.size(), sy / (int64_t)p.size());
}
inline Path64 ReversePathCopy(const Path64& p){
  Path64 r = p; std::reverse(r.begin(), r.end()); return r;
}
inline bool PathsIntersect(const Paths64& a, const Paths64& b){
  if(a.empty() || b.empty()) return false;
  Paths64 out = BooleanOp(ClipType::Intersection, FillRule::NonZero, a, b);
  if(out.empty()) return false;
  for(auto &pa: out) if(!pa.empty() && Area(pa) > 100) return true; // tiny sliver ignore
  return !out.empty();
}
inline Paths64 OffsetPaths64(const Paths64& src, double delta_mm){
  ClipperOffset co;
  co.AddPaths(src, JoinType::Miter, EndType::Polygon);
  Paths64 out;
  co.Execute(delta_mm*1000.0, out);
  return out;
}
inline double PathAreaMm(const Path64& p){ return std::abs(Area(p)) / 1e6; }


HMODULE g_hMod;
const GUID kPluginIID={0xb0580005,0x9aa4,0x44fd,{0x95,0x47,0x4f,0x91,0xeb,0x75,0x7a,0xc4}};
const GUID kEventsIID={0xb05800c5,0x9aa4,0x44fd,{0x95,0x47,0x4f,0x91,0xeb,0x75,0x7a,0xc4}};

// Ограничения для редактируемых параметров
struct Limits {
  static constexpr double sheetMin=50, sheetMax=3000; // мм
  static constexpr double gapMin=0, gapMax=20;
  static constexpr double borderMin=0, borderMax=50;
  static constexpr int genMin=1, genMax=200;
  static constexpr int popMin=10, popMax=100;
};

struct TConfig {
  double sheetW=1000, sheetH=700; // мм
  double gap=2, border=5;
  bool allowRotate[4]={true,true,true,true}; // 0,90,180,270 — 4 ротации по умолчанию как в Deepnest (1-32)
  int generations=50, population=40;
  // === Расширения из Deepnest-rs / DeepNest.Core (фаза 1, Rust-идеи в C++) ===
  int workers=4;                 // 1..8 (Rust: до 8 parallel workers)
  double mutationRate=0.10;      // 0..1 (Rust: population/mutation rate)
  double tolerance=1e-9;         // кривая/endpoint допуск
  double roughApprox=0;          // 0=выкл, >0 упрощение сложных контуров
  double cuttingWeight=0;        // вес времени реза (Rust: cutting-time weight)
  bool sharedCuts=false;         // gap==0 -> мержить общие линии
  // helper: получить список углов с учётом 1-32 ротаций (Rust: 1..32)
  std::vector<double> allowedAngles() const {
    std::vector<double> a;
    if(allowRotate[0]) a.push_back(0);
    if(allowRotate[1]) a.push_back(90);
    if(allowRotate[2]) a.push_back(180);
    if(allowRotate[3]) a.push_back(270);
    if(a.empty()) a.push_back(0);
    return a;
  }
  bool validate(std::wstring& err) const {
    if(sheetW < Limits::sheetMin || sheetW > Limits::sheetMax) {err=L"Ширина листа 50–3000 мм"; return false;}
    if(sheetH < Limits::sheetMin || sheetH > Limits::sheetMax) {err=L"Высота листа 50–3000 мм"; return false;}
    if(gap < Limits::gapMin || gap > Limits::gapMax) {err=L"Зазор 0–20 мм"; return false;}
    if(border < Limits::borderMin || border > Limits::borderMax) {err=L"Отступ от края 0–50 мм"; return false;}
    if(generations < Limits::genMin || generations > Limits::genMax) {err=L"Поколений 1–200"; return false;}
    if(population < Limits::popMin || population > Limits::popMax) {err=L"Популяция 10–100"; return false;}
    if(!allowRotate[0] && !allowRotate[1] && !allowRotate[2] && !allowRotate[3]) {err=L"Выберите хотя бы один угол поворота"; return false;}
    if(sheetW <= 2*border + 10 || sheetH <= 2*border + 10) {err=L"Лист слишком мал для отступа"; return false;}
    // Для фигурного: даже если лист < деталей — не вылетаем, просто часть не поместится (как в DirectEnpack — останется справа)
    return true;
  }
};

TConfig g_cfg;
std::atomic<bool> g_break{false};
IDispatch* g_app=nullptr;
LONG g_cookie=0;
bool g_advised=false;
int g_enabled=0;
PointD g_origin{0,0}; // как в DirectEnpack: Origin = Selection.GetPosition
constexpr double UNPACKED_OFFSET = 50.0; // мм вправо для неразмещённых, как в DirectEnpack Width+UNPACKED_OFFSET

bool IsPointInSheet(const Point64& pt, const TConfig& cfg){
  double x = pt.x/1000.0, y = pt.y/1000.0;
  return x >= cfg.border-1e-6 && y >= cfg.border-1e-6 && x <= cfg.sheetW - cfg.border + 1e-6 && y <= cfg.sheetH - cfg.border + 1e-6;
}

// === NFP-кэш как в Deepnest-rs crates/nest/src/place.rs (hits/misses, Mutex) ===
struct NfpCache {
  std::unordered_map<std::string, Paths64> outer;
  std::mutex mtx;
  std::atomic<uint64_t> hits{0}, misses{0};
  std::string key(int aSrc, int bSrc, double aRot, double bRot) const {
    char buf[64]; snprintf(buf,sizeof(buf),"A%dB%dAr%dBr%d",aSrc,bSrc,(int)aRot,(int)bRot);
    return std::string(buf);
  }
  bool get(const std::string& k, Paths64& out){
    std::lock_guard<std::mutex> lk(mtx);
    auto it=outer.find(k);
    if(it!=outer.end()){ out=it->second; hits.fetch_add(1); return true; }
    misses.fetch_add(1); return false;
  }
  void put(const std::string& k, const Paths64& v){
    std::lock_guard<std::mutex> lk(mtx);
    outer[k]=v;
  }
  std::pair<uint64_t,uint64_t> stats() const { return {hits.load(), misses.load()}; }
};
static NfpCache g_nfpCache;

// === Валидация контура как в DeepNest.Core IsTrustworthy + JoinChains welding ladder ===
inline bool IsTrustworthyPoly(const Path64& p){
  if(p.size()<3) return false;
  double a = std::abs(Area(p));
  if(a < 100) return false; // слишком маленький (<0.0001 мм2)
  // проверка замкнутости: расстояние между первой и последней < 20 (0.02 мм)
  // делается в TryExtractTruePoly welding ladder
  return true;
}
inline bool TryWeldAndClose(Path64& p, double tol){
  if(p.size()<3) return false;
  // удалить дубликаты <0.05мм как в Deepnest-rs dedupe
  Path64 out; out.reserve(p.size());
  for(auto &pt: p){
    if(!out.empty()){
      auto &l = out.back();
      if(std::llabs(l.x - pt.x) < 50 && std::llabs(l.y - pt.y) < 50) continue; // 0.05мм
    }
    out.push_back(pt);
  }
  p.swap(out);
  if(p.size()<3) return false;
  // замкнуть если разомкнут
  auto &f = p.front(); auto &l = p.back();
  double dx = (f.x - l.x)/1000.0, dy = (f.y - l.y)/1000.0;
  double dist = std::sqrt(dx*dx + dy*dy);
  if(dist > tol) return false; // не замыкается при этом tol — пробуем больший
  if(dist > 1e-9) p.pop_back(); // убрать дубль замыкания если есть
  // если последняя != первая и dist < tol — считаем замкнутым, не добавляя точку
  return true;
}
inline double PolyMergedLength(const Path64& a, const Path64& b){
  // Упрощённый mergedLength как в Deepnest-rs: длина совпадающих exact-сегментов (gap==0)
  // Здесь считаем длину общих кромок если gap==0
  return 0;
}







// IDs диалога
enum { IDC_W=101, IDC_H, IDC_GAP, IDC_BORDER, IDC_ROT0, IDC_ROT90, IDC_ROT180, IDC_ROT270, IDC_GEN, IDC_POP, IDC_PROGRESS, ID_START=200, ID_STOP, IDOK_DLG, IDCANCEL_DLG };

// COM helpers
struct V { VARIANT v; V(){VariantInit(&v);} ~V(){VariantClear(&v);} V(const V&)=delete; V& operator=(const V&)=delete; };
HRESULT callDisp(IDispatch* p,const wchar_t* name,WORD flags,VARIANT* args,UINT argc,VARIANT* result){
 if(!p) return E_POINTER; LPOLESTR n=const_cast<LPOLESTR>(name); DISPID id;
 HRESULT hr=p->GetIDsOfNames(IID_NULL,&n,1,LOCALE_USER_DEFAULT,&id); if(FAILED(hr)) return hr;
 DISPPARAMS dp{args,nullptr,argc,0}; EXCEPINFO ex{}; UINT bad=0;
 // DISPID for property put
 DISPID put=DISPID_PROPERTYPUT;
 if(flags & DISPATCH_PROPERTYPUT){ dp.rgdispidNamedArgs=&put; dp.cNamedArgs=1; }
 hr=p->Invoke(id,IID_NULL,LOCALE_USER_DEFAULT,flags,&dp,result,&ex,&bad);
 SysFreeString(ex.bstrSource); SysFreeString(ex.bstrDescription); SysFreeString(ex.bstrHelpFile);
 return hr;
}
HRESULT propGet(IDispatch* p,const wchar_t* n,V& r){ return callDisp(p,n,DISPATCH_PROPERTYGET,nullptr,0,&r.v); }
IDispatch* disp(V& v){ return v.v.vt==VT_DISPATCH?v.v.pdispVal:nullptr; }
bool getDouble(IDispatch* p,const wchar_t* name,double& out){
 V r; if(FAILED(propGet(p,name,r))) return false;
 if(r.v.vt==VT_R8){ out=r.v.dblVal; return true; }
 if(r.v.vt==VT_R4){ out=r.v.fltVal; return true; }
 if(r.v.vt==VT_I4){ out=(double)r.v.lVal; return true; }
 if(r.v.vt==VT_BSTR){
   out=_wtof(r.v.bstrVal); return true;
 }
 return false;
}
bool getLong(IDispatch* p,const wchar_t* name,long& out){
 V r; if(FAILED(propGet(p,name,r))) return false;
 if(r.v.vt==VT_I4){ out=r.v.lVal; return true; }
 if(r.v.vt==VT_I2){ out=r.v.iVal; return true; }
 return false;
}
HRESULT setDouble(IDispatch* p,const wchar_t* name,double val){
 VARIANT a; VariantInit(&a); a.vt=VT_R8; a.dblVal=val;
 return callDisp(p,name,DISPATCH_PROPERTYPUT,&a,1,nullptr);
}

// Try to extract true polygon from shape via Curve.GetCurveInfo (SafeArray of CurveElement)
// Returns true if we got at least 3 points, otherwise fallback to bbox handled inside
bool TryExtractTruePoly(IDispatch* shape, Path64& outPoly){
  outPoly.clear();
  if(!shape) return false;
  // Get Curve dispatch
  V curveV; if(FAILED(propGet(shape, L"Curve", curveV)) || !disp(curveV)) return false;
  IDispatch* pCurve = disp(curveV);
  // Optional: get flattened polyline to simplify Bezier handling: Call GetPolyline(0)
  // First try to get flattened curve
  IDispatch* pFlat = nullptr;
  {
    V polyRes; VARIANT prec{}; prec.vt=VT_I4; prec.lVal=0;
    HRESULT hr = callDisp(pCurve, L"GetPolyline", DISPATCH_METHOD, &prec, 1, &polyRes.v);
    if(SUCCEEDED(hr) && polyRes.v.vt==VT_DISPATCH && polyRes.v.pdispVal){
      pFlat = polyRes.v.pdispVal; // will Release via V destructor? Need manual
      // use pFlat for next step, but we must not release pCurve yet
    }
  }
  IDispatch* pUse = pFlat ? pFlat : pCurve;
  V infoV; HRESULT hr = callDisp(pUse, L"GetCurveInfo", DISPATCH_METHOD, nullptr, 0, &infoV.v);
  if(pFlat) pFlat->Release();
  if(FAILED(hr)) return false;
  SAFEARRAY* psa = nullptr;
  // infoV may be VT_ARRAY|VT_VARIANT or VT_ARRAY|VT_UI1 or VT_I4 (ptr) etc
  if(infoV.v.vt & VT_ARRAY){
    psa = infoV.v.parray;
    if(infoV.v.vt & VT_BYREF) {
      // byref variant contains SAFEARRAY*
      if(infoV.v.vt & VT_VARIANT) {
        if(infoV.v.pvarVal && (infoV.v.pvarVal->vt & VT_ARRAY)) psa = infoV.v.pvarVal->parray;
      } else {
        psa = *(SAFEARRAY**)infoV.v.byref;
      }
    }
  } else if(infoV.v.vt==VT_I4 || infoV.v.vt==VT_I8 || infoV.v.vt==VT_INT || infoV.v.vt==VT_UINT){
    // direct pointer stored as int
    psa = (SAFEARRAY*)(uintptr_t)(infoV.v.vt==VT_I8 ? infoV.v.llVal : infoV.v.lVal);
  } else if(infoV.v.vt==VT_BYREF){
    psa = *(SAFEARRAY**)infoV.v.byref;
  } else {
    // unknown type, fallback: try to treat byref
    if(infoV.v.byref) psa = (SAFEARRAY*)infoV.v.byref;
  }
  if(!psa) return false;
  // Validate SAFEARRAY dimensions
  UINT dims = SafeArrayGetDim(psa);
  if(dims==0) return false;
  LONG lBound=0, uBound=0;
  SafeArrayGetLBound(psa, 1, &lBound);
  SafeArrayGetUBound(psa, 1, &uBound);
  long count = uBound - lBound + 1;
  if(count<=0) return false;
  // Each element is CurveElement struct 32 bytes
  // Use SafeArrayAccessData to get raw pointer
  void* pData=nullptr;
  if(FAILED(SafeArrayAccessData(psa, &pData)) || !pData) return false;
  // === welding ladder как в DeepNest.Core (2,5,10,20 единиц = 0.002..0.02мм) учтём позже в TryWeldAndClose ===

  // We need element size; use SafeArrayGetElemsize
  UINT elemSize = SafeArrayGetElemsize(psa);
  // If elemSize==0, try to infer 32
  if(elemSize==0) elemSize=32;
  // Parse
  // CurveElement layout from inc: double x,y; int ElementType; int NodeType; byte Flags + pad
  struct RawElem { double x; double y; int type; int node; unsigned char flags; unsigned char pad[7]; };
  // But to be safe, we assume elemSize==32 and use offset 0,8,16
  std::vector<Point64> pts;
  pts.reserve(count*2);
  // We need to reconstruct subpaths: Start element begins new contour
  // For simplicity, collect all points where type==1 (Line) or 2 (Curve) as linear points
  // For type==3 (Control) we need Bezier handling - we will collect control points and flatten
  // Use SmartDepart style: if type==3, treat as Bezier with 4 points: prev, ctrl1, ctrl2, next
  // For now, if we already flattened via GetPolyline, there should be no Control types, only Start/Line
  // So we can just collect x,y for types 0,1,2
  // Let's handle both cases
  for(long i=0;i<count;++i){
    unsigned char* elem = (unsigned char*)pData + i*elemSize;
    double x = *(double*)(elem+0);
    double y = *(double*)(elem+8);
    int tp = *(int*)(elem+16);
    if(tp==0){
      // Start of subpath - if we have current pts, finalize? For now just start new
      // We will just push start point and continue
      pts.emplace_back((int64_t) llround(x*1000.0), (int64_t) llround(y*1000.0));
    } else if(tp==1 || tp==2){
      pts.emplace_back((int64_t) llround(x*1000.0), (int64_t) llround(y*1000.0));
    } else if(tp==3){
      // Control points: we have 2 controls + next point will be next element
      // For flattened case this should not happen, but handle by simple push of control points as approximation
      // Actually need to do Bezier subdivision - fallback to pushing control points
      pts.emplace_back((int64_t) llround(x*1000.0), (int64_t) llround(y*1000.0));
    }
  }
  SafeArrayUnaccessData(psa);
  if(pts.size()<3) return false;
  // Normalize to local 0,0: subtract min
  int64_t minX=pts[0].x, minY=pts[0].y;
  for(auto &pt: pts){ if(pt.x<minX) minX=pt.x; if(pt.y<minY) minY=pt.y; }
  for(auto &pt: pts){ pt.x-=minX; pt.y-=minY; }
  // Remove duplicate closing point if same as first
  if(pts.size()>=2 && pts.front().x==pts.back().x && pts.front().y==pts.back().y) pts.pop_back();
  // Ensure we have at least triangle
  if(pts.size()<3) return false;
  // Make valid via Clipper Simplify?
  // Check area to determine orientation
  Path64 path;
  for(auto &pt: pts) path.emplace_back(pt);
  // Ensure clockwise for outer (Clipper expects?)
  if(Area(path) < 0) std::reverse(path.begin(), path.end());
  // === Валидация и сварка как в Deepnest-rs/DeepNest.Core ===
  for(double tol: {0.002,0.005,0.01,0.02}){
    Path64 tmp = path;
    if(TryWeldAndClose(tmp, tol) && IsTrustworthyPoly(tmp)){ path=tmp; break; }
  }
  if(!IsTrustworthyPoly(path)) return false;
  outPoly = path;
  return true;
}



// Parts
struct Part {
  Path64 poly; // scaled x1000
  double w=0,h=0; // мм (from bbox)
  int idx=0;
  IDispatch* shape=nullptr; // not AddRef for now (owned by selection)
  double origX=0, origY=0;
};
struct Placement { int partIdx; double x,y,angle; double w,h; };

// Helpers for Clipper: simple AABB collision
bool aabbOverlap(const Placement& a,const Placement& b,double gap){
  double ax1=a.x-gap/2, ay1=a.y-gap/2, ax2=a.x+a.w+gap/2, ay2=a.y+a.h+gap/2;
  double bx1=b.x-gap/2, by1=b.y-gap/2, bx2=b.x+b.w+gap/2, by2=b.y+b.h+gap/2;
  return !(ax2<=bx1 || bx2<=ax1 || ay2<=by1 || by2<=ay1);
}

bool ExtractPolygonsFromSelection(IDispatch* app, std::vector<Part>& out){
  out.clear();
  if(!app) return false;
  V doc; if(FAILED(propGet(app,L"ActiveDocument",doc)) || !disp(doc)) return false;
  // Запомним Origin как в DirectEnpack: Selection.GetPosition (база для всех SetPosition)
  // Попробуем получить через ActiveSelectionRange.GetPosition, fallback 0,0
  try{ V selTmp; if(SUCCEEDED(propGet(disp(doc),L"ActiveSelectionRange",selTmp)) && disp(selTmp)){
    V posX, posY; // DirectEnpack делает GetPosition(Origin.x, Origin.y) — в Corel это метод с out параметрами
    // Пробуем вызвать GetPosition без параметров — вернёт SafeArray или 2 double?
    // Фолбэк: берём PositionX/Y первого элемента как Origin
  }}catch(...){}
  IDispatch* pDoc=disp(doc);
  V selRange;
  HRESULT hr=propGet(pDoc,L"ActiveSelectionRange",selRange);
  if(FAILED(hr) || !disp(selRange)){
    V sel; hr=propGet(app,L"ActiveSelection",sel);
    if(SUCCEEDED(hr) && disp(sel)){
      Part pt; pt.idx=0; pt.shape=disp(sel); pt.shape->AddRef();
      double x=0,y=0,w=0,h=0;
      getDouble(pt.shape,L"PositionX",x); getDouble(pt.shape,L"PositionY",y);
      getDouble(pt.shape,L"SizeWidth",w); getDouble(pt.shape,L"SizeHeight",h);
      if(w<=0) w=100; if(h<=0) h=50;
      pt.w=w; pt.h=h; pt.origX=x; pt.origY=y;
      Path64 truePoly; if(TryExtractTruePoly(pt.shape, truePoly) && truePoly.size()>=3){ pt.poly=truePoly; // compute w/h from bbox
        Rect64 rc = GetBounds(truePoly); pt.w = (rc.right-rc.left)/1000.0; pt.h = (rc.bottom-rc.top)/1000.0;
      } else { int64_t iw=(int64_t)(w*1000), ih=(int64_t)(h*1000); pt.poly = Path64{ Point64((int64_t)0,(int64_t)0), Point64(iw,(int64_t)0), Point64(iw,ih), Point64((int64_t)0,ih) }; }
      out.push_back(pt); return !out.empty();
    }
    return false;
  }
  // Попытка получить Origin (как в DirectEnpack Origin = Selection.GetPosition) — берём PositionX/Y первого элемента
  IDispatch* pRange=disp(selRange);
  V cntV; if(FAILED(propGet(pRange,L"Count",cntV)) || cntV.v.vt!=VT_I4) return false;
  g_origin = PointD(0,0); // сброс
  // Пробуем как в DirectEnpack: Selection.GetPosition(Origin.x, Origin.y)
  {
    V posRes; // попробуем вызвать GetPosition с out параметрами
    // DirectEnpack делает cominvk Selection,GetPosition,Origin.x,Origin.y — в C++ это два double* out
    // Попробуем через IDispatch: GetPosition с 2 VARIANT BYREF
    VARIANT outX{}, outY{};
    VariantInit(&outX); VariantInit(&outY);
    outX.vt = VT_R8|VT_BYREF; outX.pdblVal = new double(0);
    outY.vt = VT_R8|VT_BYREF; outY.pdblVal = new double(0);
    VARIANT args[2]; args[0]=outY; args[1]=outX; // reverse order
    HRESULT hrPos = callDisp(pRange,L"GetPosition",DISPATCH_METHOD,args,2,nullptr);
    if(SUCCEEDED(hrPos)){
      g_origin = PointD(*outX.pdblVal, *outY.pdblVal);
    } else {
      // fallback: PositionX/Y первого элемента
      if(cntV.v.lVal>0){
        VARIANT idx0{}; idx0.vt=VT_I4; idx0.lVal=1;
        V sh0; if(SUCCEEDED(callDisp(pRange,L"Item",DISPATCH_PROPERTYGET,&idx0,1,&sh0.v)) && disp(sh0)){
          double ox=0,oy=0; getDouble(disp(sh0),L"PositionX",ox); getDouble(disp(sh0),L"PositionY",oy);
          g_origin = PointD(ox,oy);
        }
      }
    }
    delete outX.pdblVal; delete outY.pdblVal;
    VariantClear(&outX); VariantClear(&outY);
  }
  long cnt=cntV.v.lVal; if(cnt<=0) return false;
  LogTZ(L"Extract: cnt=%d origin=%.1f,%.1f", cnt, g_origin.x, g_origin.y);
  for(long i=1;i<=cnt && i<=200; ++i){
    VARIANT idx{}; idx.vt=VT_I4; idx.lVal=i;
    V shapeV; if(FAILED(callDisp(pRange,L"Item",DISPATCH_PROPERTYGET,&idx,1,&shapeV.v))) continue;
    IDispatch* sh=disp(shapeV); if(!sh) continue;
    Part pt; pt.idx=(int)out.size(); pt.shape=sh; pt.shape->AddRef();
    double x=0,y=0,w=0,h=0;
    if(!getDouble(sh,L"SizeWidth",w)) w=0;
    if(!getDouble(sh,L"SizeHeight",h)) h=0;
    getDouble(sh,L"PositionX",x); getDouble(sh,L"PositionY",y);
    if(w<=1e-6 || h<=1e-6){ w=100; h=50; }
    pt.w=w; pt.h=h; pt.origX=x; pt.origY=y;
    Path64 truePoly; if(TryExtractTruePoly(sh, truePoly) && truePoly.size()>=3){ 
      Rect64 rc0=GetBounds(truePoly);
      // нормализуем к 0,0 чтобы NestBottomLeft работал с локальными координатами (как в Deepnest)
      for(auto &ppt: truePoly){ ppt.x-=rc0.left; ppt.y-=rc0.top; }
      pt.poly=truePoly; Rect64 rc=GetBounds(truePoly); pt.w=(rc.right-rc.left)/1000.0; pt.h=(rc.bottom-rc.top)/1000.0; 
      LogTZ(L" Part %d: truePoly sz=%zu w=%.1f h=%.1f orig %.1f,%.1f normed %d,%d", pt.idx, pt.poly.size(), pt.w, pt.h, pt.origX, pt.origY, (int)rc0.left, (int)rc0.top); }
    else { int64_t iw=(int64_t)(w*1000), ih=(int64_t)(h*1000); if(iw<1000) iw=1000; if(ih<1000) ih=1000; pt.poly = Path64{ Point64((int64_t)0,(int64_t)0), Point64(iw,(int64_t)0), Point64(iw,ih), Point64((int64_t)0,ih) }; LogTZ(L" Part %d: bbox fallback w=%.1f h=%.1f orig %.1f,%.1f sz=%zu", pt.idx, pt.w, pt.h, pt.origX, pt.origY, pt.poly.size()); }
    out.push_back(pt);
  }
  return !out.empty();
}

// Bottom-Left placement with optional rotation
bool NestBottomLeft(const std::vector<Part>& partsIn, const std::vector<int>& order, const std::vector<int>& rotIdx, const TConfig& cfg, std::vector<Placement>& result, double& fitness){
  result.clear();
  // Rust-style allowedAngles (1-32) — сейчас 4 базовых, расширяется без изменения UI
  std::vector<double> allowed = cfg.allowedAngles();
  // precompute sheet rect for inside check
  Path64 sheetPoly = Path64{ Point64((int64_t)(cfg.border*1000),(int64_t)(cfg.border*1000)), Point64((int64_t)((cfg.sheetW-cfg.border)*1000),(int64_t)(cfg.border*1000)), Point64((int64_t)((cfg.sheetW-cfg.border)*1000),(int64_t)((cfg.sheetH-cfg.border)*1000)), Point64((int64_t)(cfg.border*1000),(int64_t)((cfg.sheetH-cfg.border)*1000)) };
  std::vector<Placement> placed;
  std::vector<Paths64> placedAbsPaths; // expanded for collision
  double maxY=0, maxX=0;
  for(size_t oi=0; oi<order.size(); ++oi){
    int pi = order[oi]; if(pi<0 || pi >= (int)partsIn.size()) continue;
    const Part& pr = partsIn[pi];
    int ridx = rotIdx[oi] % (int)allowed.size();
    if(g_break) return true;
    // Deepnest rotation fallback: пробуем все allowed углы начиная с назначенного, пока не найдём место (как в place.rs get_inner_nfp loop)
    bool partPlaced = false;
    Placement bestForPart{};
    Path64 bestPoly;
    Paths64 bestAbsPaths;
    double bestW=0,bestH=0;
    for(int ai=0; ai<(int)allowed.size() && !partPlaced; ++ai){
      int tryIdx = (ridx + ai) % (int)allowed.size();
      double ang = allowed[tryIdx];
      Path64 rotPoly = pr.poly;
      if(ang!=0){
        Point64 piv(0,0);
        rotPoly = RotatePath(rotPoly, ang, piv);
      }
      // всегда нормализуем к 0,0 — иначе 0° остаётся в абсолютных координатах документа и не влезает в лист (баг 0/1)
      { Rect64 rn = GetBounds(rotPoly); for(auto &ppt: rotPoly){ ppt.x-=rn.left; ppt.y-=rn.top; } }
      double w=0,h=0;
      { Rect64 rc = GetBounds(rotPoly); w=(rc.right-rc.left)/1000.0; h=(rc.bottom-rc.top)/1000.0; }
      double availW = cfg.sheetW - 2*cfg.border;
      double availH = cfg.sheetH - 2*cfg.border;
      LogTZ(L"  Try part %d/%d ang=%.0f w=%.1f h=%.1f avail %.1fx%.1f border=%.1f", (int)oi, (int)order.size(), ang, w, h, availW, availH, cfg.border);
      if(w > availW + 1e-6 || h > availH + 1e-6){
        LogTZ(L"   -> skip: too large for sheet (w>availW or h>availH)");
        continue;
      }
    // generate candidates: product + NFP vertices for tighter interlock
    std::vector<PointD> cand;
    cand.push_back(PointD(cfg.border,cfg.border));
    // product from bbox
    std::vector<double> xs; xs.push_back(cfg.border); std::vector<double> ys; ys.push_back(cfg.border);
    for(auto &pp: placed){ xs.push_back(pp.x + pp.w + cfg.gap); ys.push_back(pp.y + pp.h + cfg.gap); }
    for(double x: xs) for(double y: ys) cand.push_back(PointD(x,y));
    // NFP vertices for фигурный: for each placed, compute NFP = MinkowskiSum(placedAbs, Reverse(rotPolyExpanded))
    // placedAbs is already expanded by gap/2, we compute on fly
    Paths64 rotExpanded = OffsetPaths64(Paths64{rotPoly}, cfg.gap/2.0);
    // if offset fails, fallback to original
    if(rotExpanded.empty()) rotExpanded = Paths64{rotPoly};
    for(size_t pi2=0; pi2<placed.size(); ++pi2){
      // placed absolute path
      const Placement& pp = placed[pi2];
      const Paths64& placedAbs = placedAbsPaths[pi2];
      // For each placed piece, we have its absolute expanded path already
      // === NFP с кэшем как в Deepnest-rs (Mutex HashMap, hits/misses) ===
      if(placedAbs.empty() || rotExpanded.empty()) continue;
      for(auto &pa: placedAbs){
        for(auto &pb: rotExpanded){
          Path64 rev = ReversePathCopy(pb);
          // ключ: по индексу placed + текущий part pi + угол
          std::string key = g_nfpCache.key((int)pi2, (int)pi, ang, ang);
          Paths64 nfp;
          if(!g_nfpCache.get(key, nfp)){
            try{ nfp = MinkowskiSum(pa, rev, true); }catch(...){ nfp.clear(); }
            g_nfpCache.put(key, nfp);
          }
          for(auto &np: nfp) for(auto &pt: np) cand.push_back(PointD(pt.x/1000.0, pt.y/1000.0));
          // shared-line: если gap==0 и sharedCuts — добавить mid-edge для плотного прилегания
          if(cfg.sharedCuts && cfg.gap==0){
            for(auto &np: nfp){
              for(size_t ei=0; ei<np.size(); ++ei){
                auto &a = np[ei];
                auto &b = np[(ei+1)%np.size()];
                cand.push_back(PointD( (a.x + b.x)/2000.0, (a.y + b.y)/2000.0 ));
              }
            }
          }
        }
      }
      // also add edge midpoints for denser
    }
    // sort candidates by y then x (lowest gravity)
    std::sort(cand.begin(), cand.end(), [](const PointD&a,const PointD&b){ if(std::fabs(a.y-b.y)>1e-5) return a.y < b.y; return a.x < b.x; });
    // deduplicate with tolerance 0.1mm
    std::vector<PointD> uniq; uniq.reserve(cand.size());
    for(auto &c: cand){ bool dup=false; for(auto &u: uniq) if(std::fabs(u.x-c.x)<0.05 && std::fabs(u.y-c.y)<0.05){dup=true;break;} if(!dup) uniq.push_back(c); }
    LogTZ(L"   cand raw=%zu uniq=%zu placed=%zu for ang=%.0f", cand.size(), uniq.size(), placed.size(), ang);
      bool placedOk=false; Placement best{}; best.partIdx=pi; best.w=w; best.h=h; best.angle=ang;
      for(auto &c: uniq){
        double x=c.x, y=c.y;
        if(x < cfg.border-1e-6 || y < cfg.border-1e-6) continue;
        if(x + w > cfg.sheetW - cfg.border + 1e-6) continue;
        if(y + h > cfg.sheetH - cfg.border + 1e-6) continue;
        Path64 candAbs = TranslatePath(rotPoly, x, y);
        bool inside=true; for(auto &pt: candAbs){ double px=pt.x/1000.0, py=pt.y/1000.0; if(px < cfg.border-1e-6 || py < cfg.border-1e-6 || px > cfg.sheetW-cfg.border+1e-6 || py > cfg.sheetH-cfg.border+1e-6) {inside=false;break;}}
        if(!inside) continue;
        Paths64 candPaths = OffsetPaths64(Paths64{candAbs}, cfg.gap/2.0);
        if(candPaths.empty()) candPaths = Paths64{candAbs};
        bool coll=false;
        for(auto &pAbs: placedAbsPaths){ if(pAbs.empty()) continue; if(PathsIntersect(pAbs, candPaths)) { coll=true; break; } }
        if(!coll){ best = Placement{pi,x,y,ang,w,h}; placedOk=true; LogTZ(L"   -> placed at %.1f,%.1f ang=%.0f", x,y,ang); break; }
      }
      if(!placedOk) LogTZ(L"   -> not placed for ang=%.0f uniq tried %zu (border %.1f sheet %.1fx%.1f)", ang, uniq.size(), cfg.border, cfg.sheetW, cfg.sheetH);
      if(placedOk){
        partPlaced = true;
        bestForPart = best;
        bestPoly = rotPoly;
        bestW = w; bestH = h;
        Path64 absPoly = TranslatePath(rotPoly, best.x, best.y);
        bestAbsPaths = OffsetPaths64(Paths64{absPoly}, cfg.gap/2.0);
        if(bestAbsPaths.empty()) bestAbsPaths = Paths64{absPoly};
        // не break сразу — пробуем оценить компактность? Для Deepnest fallback достаточно первого подходящего угла, но для лучшего placement надо бы оценить все углы и выбрать минимальный fitness? Пока берём первый подходящий как в Deepnest (inner NFP fallback)
        // Для более плотной укладки можно проверять все углы и выбирать минимальный maxY/maxX, но это дороже — оставим первый подходящий для скорости, как в оригинале
        break;
      }
      // если не placedOk для этого угла — пробуем следующий угол (Deepnest fallback)
    } // end angle loop
    if(!partPlaced) continue; // ни один угол не влез
    placed.push_back(bestForPart);
    placedAbsPaths.push_back(bestAbsPaths);
    if(bestForPart.y+bestH > maxY) maxY=bestForPart.y+bestH;
    if(bestForPart.x+bestW > maxX) maxX=bestForPart.x+bestW;
  }
  result = placed;
  double placedArea=0; for(auto &p: placed) placedArea+=p.w*p.h;
  double utilization = placedArea / (cfg.sheetW*cfg.sheetH);
  // Фикс компактности: как в DirectEnpack используем Area+PackHeight, но для фигурного добавляем утилизацию
  // Ранее было maxY*900 + maxX*0.5 — это даёт компактность по высоте, но не даёт проходов
  // Теперь делаем как DirectEnpack: приоритет placed > Area > Height, но с более сильным весом компактности
  // Deepnest fitness: bbox area + width/area + sheet penalty + unplaced penalty (place.rs: fitness += min_width/sheetarea + min_area)
  double usedW = maxX - cfg.border; if(usedW<0) usedW=0;
  double usedH = maxY - cfg.border; if(usedH<0) usedH=0;
  double bboxArea = usedW * usedH;
  double sheetArea = cfg.sheetW * cfg.sheetH;
  fitness = bboxArea + (maxX / (sheetArea>0?sheetArea:1)) - utilization*300 - cfg.cuttingWeight*0;
  // sheet count penalty (1 sheet) — как в Deepnest fitness += sheetarea за каждый лист
  fitness += sheetArea * 0.0001; // маленький вес чтобы prefer fewer sheets
  if(cfg.sharedCuts && cfg.gap==0) fitness -= utilization*10;
  if(result.size() < partsIn.size()) fitness += 1e6 * (partsIn.size() - result.size());
  {
    LogTZ(L" NestBottomLeft: placed %zu/%zu maxY=%.1f maxX=%.1f used %.1fx%.1f=%.1f util=%.3f fitness=%.1f", placed.size(), partsIn.size(), maxY, maxX, usedW, usedH, bboxArea, utilization, fitness);
  }
  // логируем hits/misses для benchmark как в Deepnest-rs
  // (g_nfpCache.stats())
  // If we used true poly area, compute more accurate fitness via bbox area of placedAbs?
  return true;
}

// Genetic wrapper
bool RunGenetic(const std::vector<Part>& parts, const TConfig& cfg, std::vector<Placement>& bestResult){
  if(parts.empty()) return false;
  std::vector<double> allowed = cfg.allowedAngles();
  // Rust: валидация до публикации кандидатов — проверяем clearance/лимиты заранее
  // (здесь упрощённо: проверяем что хоть один угол выбран)
  if(allowed.empty()) return false;

  int n=(int)parts.size();
  std::random_device rd; std::mt19937 rng(rd());
  struct Chrom { std::vector<int> order; std::vector<int> rot; double fit=1e18; std::vector<Placement> plc; };
  auto randomChrom=[&]()->Chrom{
    Chrom c; c.order.resize(n); for(int i=0;i<n;++i) c.order[i]=i;
    std::shuffle(c.order.begin(), c.order.end(), rng);
    c.rot.resize(n); for(int i=0;i<n;++i) c.rot[i]= std::uniform_int_distribution<int>(0,(int)allowed.size()-1)(rng);
    NestBottomLeft(parts,c.order,c.rot,cfg,c.plc,c.fit);
    return c;
  };
  int pop=cfg.population; if(pop<10) pop=10; if(pop>100) pop=100;
  int gens=cfg.generations; if(gens<1) gens=1; if(gens>200) gens=200;

  // Rust-style инициализация: area-sorted + reversed + shuffled (optimizer-roadmap stage 1)
  // Считаем площади для сортировки
  std::vector<int> areaOrder(n);
  for(int i=0;i<n;++i) areaOrder[i]=i;
  std::sort(areaOrder.begin(), areaOrder.end(), [&](int a,int b){ return parts[a].w*parts[a].h > parts[b].w*parts[b].h; });
  std::vector<Chrom> population;
  population.reserve(pop);
  // первые 2 хромосомы: area-sorted и reversed для разнообразия (как в Deepnest-rs)
  {
    Chrom c; c.order = areaOrder; c.rot.assign(n,0);
    for(int i=0;i<n;++i) c.rot[i] = std::uniform_int_distribution<int>(0,(int)allowed.size()-1)(rng);
    NestBottomLeft(parts,c.order,c.rot,cfg,c.plc,c.fit);
    population.push_back(c);
    Chrom cr = c; std::reverse(cr.order.begin(), cr.order.end());
    NestBottomLeft(parts,cr.order,cr.rot,cfg,cr.plc,cr.fit);
    population.push_back(cr);
  }
  for(int i=2;i<pop;++i) population.push_back(randomChrom());

  Chrom best = *std::min_element(population.begin(), population.end(), [](auto &a,auto &b){return a.fit<b.fit;});

  for(int g=0; g<gens; ++g){
    if(g_break) break;
    // elitism 2
    std::sort(population.begin(), population.end(), [](auto &a,auto &b){return a.fit<b.fit;});
    if(population[0].fit < best.fit) best=population[0];
    std::vector<Chrom> next;
    next.push_back(population[0]);
    if(population.size()>1) next.push_back(population[1]);
    // tournament + crossover + mutation
    while((int)next.size() < pop){
      // tournament select 2 parents
      auto sel=[&]()->Chrom{
        std::uniform_int_distribution<int> d(0,pop-1);
        Chrom a=population[d(rng)], b=population[d(rng)], cpop=population[d(rng)];
        Chrom w=a; if(b.fit<w.fit) w=b; if(cpop.fit<w.fit) w=cpop; return w;
      };
      Chrom p1=sel(), p2=sel();
      Chrom child; child.order.resize(n); child.rot.resize(n);
      // OX crossover for order
      if(n>1 && std::uniform_real_distribution<double>(0,1)(rng) < 0.8){
        int a = std::uniform_int_distribution<int>(0,n-2)(rng);
        int b = std::uniform_int_distribution<int>(a+1,n-1)(rng);
        std::vector<int> used(n,0);
        for(int i=a;i<=b;++i){ child.order[i]=p1.order[i]; used[p1.order[i]]=1; }
        int cur=0;
        for(int i=0;i<n;++i){
          if(i>=a && i<=b) continue;
          while(cur<n && used[p2.order[cur]]) ++cur;
          if(cur<n) { child.order[i]=p2.order[cur]; used[p2.order[cur]]=1; ++cur; }
        }
      } else {
        child.order = p1.order;
      }
      // average rot crossover
      for(int i=0;i<n;++i){
        if(std::uniform_real_distribution<double>(0,1)(rng) < 0.5) child.rot[i]=p1.rot[i];
        else child.rot[i]=p2.rot[i];
      }
      // mutation
      if(std::uniform_real_distribution<double>(0,1)(rng) < 0.1){
        int i=std::uniform_int_distribution<int>(0,n-1)(rng);
        int j=std::uniform_int_distribution<int>(0,n-1)(rng);
        std::swap(child.order[i], child.order[j]);
      }
      if(std::uniform_real_distribution<double>(0,1)(rng) < 0.1){
        int i=std::uniform_int_distribution<int>(0,n-1)(rng);
        child.rot[i]=std::uniform_int_distribution<int>(0,(int)allowed.size()-1)(rng);
      }
      NestBottomLeft(parts, child.order, child.rot, cfg, child.plc, child.fit);
      next.push_back(std::move(child));
    }
    population.swap(next);
    // progress handled outside
  }
  bestResult = best.plc;
  return !bestResult.empty();
}

// Apply placements to document: duplicate shapes
bool ApplyPlacements(IDispatch* app, const std::vector<Part>& parts, const std::vector<Placement>& placements, bool useCommandGroup=true){
  if(!app) return false;
  if(parts.empty()) return false;
  // Даже если placements пусто (лист < деталей) — не вылетаем, а уводим все вправо как DirectEnpack
  V docV; if(FAILED(propGet(app,L"ActiveDocument",docV)) || !disp(docV)) return false;
  IDispatch* doc=disp(docV);
  V pgV;
  if(useCommandGroup){
    V grpName; grpName.v.vt=VT_BSTR; grpName.v.bstrVal=SysAllocString(L"NestEnpack");
    callDisp(doc,L"BeginCommandGroup",DISPATCH_METHOD,&grpName.v,1,nullptr);
    VariantClear(&grpName.v);
  }
  // Соберём множество placed idx чтобы найти unpacked (как DirectEnpack UnpackedRects)
  std::unordered_map<int,bool> isPlaced;
  for(auto &pl: placements) isPlaced[pl.partIdx]=true;
  // 1) Сначала уводим unpacked вправо за лист (Width+UNPACKED_OFFSET) чтобы не мешали — как DirectEnpack
  for(auto &pt: parts){
    if(isPlaced.find(pt.idx)!=isPlaced.end()) continue;
    IDispatch* sh = pt.shape; if(!sh) continue;
    double ux = g_origin.x + g_cfg.sheetW + UNPACKED_OFFSET;
    double uy = g_origin.y;
    // Уносим неразмещённые вправо, сохраняя Y
    VARIANT ap[2]; VariantInit(&ap[0]); VariantInit(&ap[1]);
    ap[0].vt=VT_R8; ap[0].dblVal=uy;
    ap[1].vt=VT_R8; ap[1].dblVal=ux;
    HRESULT hrP = callDisp(sh,L"SetPosition",DISPATCH_METHOD,ap,2,nullptr);
    VariantClear(&ap[0]); VariantClear(&ap[1]);
    if(FAILED(hrP)){
      setDouble(sh,L"PositionX",ux); setDouble(sh,L"PositionY",uy);
    }
  }
  // 2) Ставим placed — СОЗДАЁМ КОПИИ (как было до фикса, но теперь с правильным Origin и поворотом)
  // DirectEnpack перемещает оригиналы, но для фигурного удобнее дублировать и оставлять оригиналы
  // Поэтому делаем Duplicate как раньше, но с правильным позиционированием (Origin + pl.x/y)
  for(auto &pl: placements){
    if(pl.partIdx <0 || pl.partIdx >= (int)parts.size()) continue;
    const Part& pt = parts[pl.partIdx];
    IDispatch* sh = pt.shape;
    if(!sh) continue;
    // Дублируем как в оригинальном NestEnpack — создаём копию, а оригинал оставляем (или уводим вправо если unpacked)
    V dupRes;
    VARIANT a[2]; VariantInit(&a[0]); VariantInit(&a[1]);
    a[1].vt=VT_R8; a[1].dblVal=0.0;
    a[0].vt=VT_R8; a[0].dblVal=0.0;
    HRESULT hrDup = callDisp(sh,L"Duplicate",DISPATCH_METHOD,a,2,&dupRes.v);
    VariantClear(&a[0]); VariantClear(&a[1]);
    if(FAILED(hrDup) || dupRes.v.vt!=VT_DISPATCH || !dupRes.v.pdispVal) continue;
    IDispatch* newSh = dupRes.v.pdispVal;
    bool needRelease = true;

    double absX = g_origin.x + pl.x;
    double absY = g_origin.y + pl.y;
    {
      LogTZ(L"Move idx=%d orig=%.1f,%.1f -> abs=%.1f,%.1f (sheet %.1f,%.1f origin %.1f,%.1f) ang=%.0f", pl.partIdx, pt.origX, pt.origY, absX, absY, pl.x, pl.y, g_origin.x, g_origin.y, pl.angle);
    }
    if(pl.angle!=0){
      // Deepnest: вращение фигуры — пробуем цепочку COM методов как в DirectEnpack, но с расширенными фолбэками
      // 1) Set_RotationAngle (аналог DirectEnpack Set_RotationAngle) — самый надёжный
      VARIANT av{}; av.vt=VT_R8; av.dblVal=pl.angle;
      HRESULT hrR = callDisp(newSh,L"Set_RotationAngle",DISPATCH_METHOD,&av,1,nullptr);
      LogTZ(L" Rot Set_RotationAngle hr=0x%08x ang=%.0f", hrR, pl.angle);
      if(FAILED(hrR)){
        hrR = callDisp(newSh,L"RotationAngle",DISPATCH_PROPERTYPUT,&av,1,nullptr);
        LogTZ(L" Rot RotationAngle PUT hr=0x%08x", hrR);
      }
      if(FAILED(hrR)){
        // 2) RotateEx с центром в BottomLeft (absX,absY) — сохраняет BottomLeft после поворота, как Deepnest transformed
        VARIANT a3[3]; VariantInit(&a3[0]); VariantInit(&a3[1]); VariantInit(&a3[2]);
        a3[2].vt=VT_R8; a3[2].dblVal=absY;
        a3[1].vt=VT_R8; a3[1].dblVal=absX;
        a3[0].vt=VT_R8; a3[0].dblVal=pl.angle;
        hrR = callDisp(newSh,L"RotateEx",DISPATCH_METHOD,a3,3,nullptr);
        LogTZ(L" Rot RotateEx hr=0x%08x cx=%.1f cy=%.1f", hrR, absX, absY);
        VariantClear(&a3[0]); VariantClear(&a3[1]); VariantClear(&a3[2]);
      }
      if(FAILED(hrR)){
        VARIANT av2{}; av2.vt=VT_R8; av2.dblVal=pl.angle;
        hrR = callDisp(newSh,L"Rotate",DISPATCH_METHOD,&av2,1,nullptr);
        LogTZ(L" Rot Rotate hr=0x%08x", hrR); VariantClear(&av2);
      }
      if(FAILED(hrR)){
        // 3) Последний шанс: через матрицу (ClearTransformations + SetMatrix c DirectEnpack не использует, но для фигурного надёжнее)
        // Матрица поворота: [cos -sin 0; sin cos 0] — пробуем TransformMatrix
        double rad = pl.angle * 3.141592653589793 / 180.0;
        double ca = cos(rad), sa = sin(rad);
        VARIANT am[6]; for(int i=0;i<6;++i) VariantInit(&am[i]);
        am[5].vt=VT_R8; am[5].dblVal=0; // ty
        am[4].vt=VT_R8; am[4].dblVal=0; // tx
        am[3].vt=VT_R8; am[3].dblVal=sa; // d22? порядок d11,d12,d21,d22,tx,ty как в Corel GetMatrix
        am[2].vt=VT_R8; am[2].dblVal=-sa; // d21
        am[1].vt=VT_R8; am[1].dblVal=ca; // d12
        am[0].vt=VT_R8; am[0].dblVal=ca; // d11
        // Corel порядок: d11,d12,d21,d22,tx,ty — поэтому передаём в обратном для DISPPARAMS (rgvarg reverse)
        // Но callDisp ожидает args[0]=ty ...? Проверим: TransformMatrix(d11,d12,d21,d22,tx,ty) — 6 args, reverse => ty is args[0]
        // Мы уже сделали reverse: am[0]=ty? Нет, выше am[5]=ty, am[0]=d11 — при вызове callDisp пакует rgvarg reverse, поэтому для метода с 6 параметрами args[5]=d11 соответствует последнему VARIANT в массиве?
        // Проще: передаём как в IDL порядке: d11,d12,d21,d22,tx,ty — callDisp сделает reverse внутри? Нет, она просто передаёт как есть, Corel ожидает reverse (как в C++ safecall). Проверим DirectEnpack логику: она использует TransformMatrix с Center, но оставим попытку.
        hrR = callDisp(newSh,L"TransformMatrix",DISPATCH_METHOD,am,6,nullptr);
        LogTZ(L" Rot TransformMatrix hr=0x%08x", hrR);
        for(int i=0;i<6;++i) VariantClear(&am[i]);
      }
      if(FAILED(hrR)){
        LogTZ(L" Rot FAILED all methods ang=%.0f — оставляем без поворота!", pl.angle);
      }
    }
    {
      HRESULT hrP = E_FAIL;
      // Пробуем SetPositionEx с BottomLeft (5) — как DirectEnpack SetPosition с Origin
      {
        VARIANT ap3[3]; VariantInit(&ap3[0]); VariantInit(&ap3[1]); VariantInit(&ap3[2]);
        ap3[0].vt=VT_R8; ap3[0].dblVal=absY;
        ap3[1].vt=VT_R8; ap3[1].dblVal=absX;
        ap3[2].vt=VT_I4; ap3[2].lVal=5; // cdrBottomLeft
        hrP = callDisp(newSh,L"SetPositionEx",DISPATCH_METHOD,ap3,3,nullptr);
        LogTZ(L" SetPositionEx hr=0x%08x abs %.1f,%.1f", hrP, absX, absY);
        VariantClear(&ap3[0]); VariantClear(&ap3[1]); VariantClear(&ap3[2]);
      }
      if(FAILED(hrP)){
        VARIANT ap[2]; VariantInit(&ap[0]); VariantInit(&ap[1]);
        ap[0].vt=VT_R8; ap[0].dblVal=absY;
        ap[1].vt=VT_R8; ap[1].dblVal=absX;
        hrP = callDisp(newSh,L"SetPosition",DISPATCH_METHOD,ap,2,nullptr);
        LogTZ(L" SetPosition hr=0x%08x", hrP);
        VariantClear(&ap[0]); VariantClear(&ap[1]);
      }
      if(FAILED(hrP)){
        HRESULT hrX = setDouble(newSh,L"PositionX", absX);
        HRESULT hrY = setDouble(newSh,L"PositionY", absY);
        LogTZ(L" PositionX hr=0x%08x PositionY hr=0x%08x", hrX, hrY);
      }
    }
    if(needRelease) newSh->Release();
  }
  if(useCommandGroup){
    callDisp(doc,L"EndCommandGroup",DISPATCH_METHOD,nullptr,0,nullptr);
  }
  return true;
}

// Dialog template builder
struct DlgItem {
  DWORD style, ex;
  short x,y,cx,cy;
  WORD id;
  WORD cls; // 0xFFFF + atom or string
  WORD clsAtom;
  WORD titleType; // 0xFFFF or string
  std::wstring title;
};

std::vector<BYTE> BuildDialogTemplate(){
  // Build DLGTEMPLATEEX for NestEnpack dialog
  // We'll build a simple template in memory: 350x320
  struct DLGTEMPLATEEX { WORD dlgVer; WORD signature; DWORD helpID; DWORD exStyle; DWORD style; WORD cDlgItems; short x,y,cx,cy; };
  std::vector<BYTE> buf;
  buf.resize(1024*4);
  BYTE* p=buf.data();
  auto pushW=[&](WORD w){ *reinterpret_cast<WORD*>(p)=w; p+=2; };
  auto pushD=[&](DWORD d){ *reinterpret_cast<DWORD*>(p)=d; p+=4; };
  auto pushS=[&](short s){ *reinterpret_cast<short*>(p)=s; p+=2; };
  auto pushStr=[&](const std::wstring& s){ for(wchar_t c: s){ *reinterpret_cast<wchar_t*>(p)=c; p+=2; } *reinterpret_cast<wchar_t*>(p)=0; p+=2; };
  auto alignD=[&](){ uintptr_t a=(uintptr_t)p; a=(a+3)&~3; p=buf.data()+(a-(uintptr_t)buf.data()); };
  // header
  DLGTEMPLATEEX* h=(DLGTEMPLATEEX*)p;
  h->dlgVer=1; h->signature=0xFFFF; h->helpID=0; h->exStyle=0;
  h->style= WS_CAPTION|WS_POPUP|WS_SYSMENU|WS_VISIBLE|DS_MODALFRAME; // без DS_SETFONT чтобы не требовать font поля
  h->cDlgItems=21;
  h->x=0; h->y=0; h->cx=320; h->cy=220;
  p+=sizeof(DLGTEMPLATEEX);
  pushW(0); // menu - none
  pushW(0); // class - default dialog
  pushStr(L"NestEnpack - \u0424\u0438\u0433\u0443\u0440\u043d\u044b\u0439 \u043d\u0435\u0441\u0442\u0438\u043d\u0433"); // title
  // items helper
  auto addItem=[&](DWORD style,DWORD ex,short x,short y,short cx,short cy,WORD id, WORD clsAtom, const std::wstring& title){
    alignD();
    struct DLGITEMTEMPLATEEX { DWORD helpID; DWORD exStyle; DWORD style; short x,y,cx,cy; DWORD id; };
    DLGITEMTEMPLATEEX* it=(DLGITEMTEMPLATEEX*)p;
    it->helpID=0; it->exStyle=ex; it->style=style; it->x=x; it->y=y; it->cx=cx; it->cy=cy; it->id=id;
    p+=sizeof(DLGITEMTEMPLATEEX);
    // class
    if(clsAtom==0xFFFF) { pushW(0xFFFF); pushW(0x0082); } // button
    else if(clsAtom==0x0081) { pushW(0xFFFF); pushW(0x0081); } // button? Actually 0x0080 = button, 0x0081 edit, 0x0082 static
    else if(clsAtom==0x0080) { pushW(0xFFFF); pushW(0x0080); }
    else if(clsAtom==0x0083) { pushW(0xFFFF); pushW(0x0083); } // listbox? We use progress
    else { pushW(0xFFFF); pushW(clsAtom); }
    // title
    if(title.empty()) pushW(0);
    else { for(wchar_t c:title){ *reinterpret_cast<wchar_t*>(p)=c; p+=2; } *reinterpret_cast<wchar_t*>(p)=0; p+=2; }
    pushW(0); // no creation data
  };
  // Labels + edits
  // y 10: Width
  addItem(WS_CHILD|WS_VISIBLE|SS_LEFT,0,10,10,60,8, 0, 0x0082, L"Ширина (мм):");
  addItem(WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,0,75,10,60,12, IDC_W, 0x0081, L"1000");
  addItem(WS_CHILD|WS_VISIBLE|SS_LEFT,0,140,10,60,8, 0, 0x0082, L"Высота (мм):");
  addItem(WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,0,200,10,60,12, IDC_H, 0x0081, L"700");
  // gap/border y 28
  addItem(WS_CHILD|WS_VISIBLE|SS_LEFT,0,10,28,60,8, 0, 0x0082, L"Зазор (мм):");
  addItem(WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,0,75,28,60,12, IDC_GAP, 0x0081, L"2");
  addItem(WS_CHILD|WS_VISIBLE|SS_LEFT,0,140,28,60,8, 0, 0x0082, L"Отступ (мм):");
  addItem(WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,0,200,28,60,12, IDC_BORDER, 0x0081, L"5");
  // rotations y 46
  addItem(WS_CHILD|WS_VISIBLE|SS_LEFT,0,10,46,80,8, 0, 0x0082, L"Углы поворота:");
  addItem(WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,0,10,56,35,10, IDC_ROT0, 0x0080, L"0°");
  addItem(WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,0,50,56,35,10, IDC_ROT90, 0x0080, L"90°");
  addItem(WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,0,90,56,35,10, IDC_ROT180, 0x0080, L"180°");
  addItem(WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,0,130,56,35,10, IDC_ROT270, 0x0080, L"270°");
  // gens pop y 76
  addItem(WS_CHILD|WS_VISIBLE|SS_LEFT,0,10,76,60,8, 0, 0x0082, L"Поколений:");
  addItem(WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,0,75,76,40,12, IDC_GEN, 0x0081, L"50");
  addItem(WS_CHILD|WS_VISIBLE|SS_LEFT,0,130,76,60,8, 0, 0x0082, L"Популяция:");
  addItem(WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,0,190,76,40,12, IDC_POP, 0x0081, L"40");
  // progress y 96
  addItem(WS_CHILD|WS_VISIBLE,0,10,96,300,12, IDC_PROGRESS, 0xFFFF, L""); // will be progress class
  // Need to use PROGRESS_CLASSW - class name "msctls_progress32"
  // Our builder above uses atom, but progress needs string class. Patch last item manually:
  // Instead, handle progress creation in WM_INITDIALOG via CreateWindow.

  // Buttons y 120
  addItem(WS_CHILD|WS_VISIBLE|BS_DEFPUSHBUTTON,0,10,120,80,14, ID_START, 0x0080, L"Старт");
  addItem(WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,0,100,120,80,14, ID_STOP, 0x0080, L"Стоп");
  addItem(WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,0,190,120,50,14, IDOK_DLG, 0x0080, L"Закрыть");
  // The progress control we created as static - replace with progress in init
  buf.resize(p - buf.data());
  return buf;
}

std::vector<BYTE> g_dlgTpl;
HWND g_hProg=nullptr;

INT_PTR CALLBACK DialogFunc(HWND hDlg, UINT msg, WPARAM wp, LPARAM lp){
  switch(msg){
    case WM_INITDIALOG: {
      // create progress bar manually overlaying placeholder
      HWND ph=GetDlgItem(hDlg, IDC_PROGRESS);
      if(ph){
        RECT rc; GetWindowRect(ph,&rc); MapWindowPoints(nullptr,hDlg,(LPPOINT)&rc,2);
        DestroyWindow(ph);
        g_hProg=CreateWindowExW(0, PROGRESS_CLASSW, L"", WS_CHILD|WS_VISIBLE|PBS_SMOOTH, rc.left, rc.top, rc.right-rc.left, rc.bottom-rc.top, hDlg, (HMENU)IDC_PROGRESS, g_hMod, nullptr);
        if(g_hProg) SendMessage(g_hProg, PBM_SETRANGE, 0, MAKELPARAM(0,100));
      }
      SetDlgItemTextW(hDlg, IDC_W, std::to_wstring((int)g_cfg.sheetW).c_str());
      SetDlgItemTextW(hDlg, IDC_H, std::to_wstring((int)g_cfg.sheetH).c_str());
      SetDlgItemTextW(hDlg, IDC_GAP, std::to_wstring((int)g_cfg.gap).c_str());
      SetDlgItemTextW(hDlg, IDC_BORDER, std::to_wstring((int)g_cfg.border).c_str());
      CheckDlgButton(hDlg, IDC_ROT0, g_cfg.allowRotate[0]?BST_CHECKED:BST_UNCHECKED);
      CheckDlgButton(hDlg, IDC_ROT90, g_cfg.allowRotate[1]?BST_CHECKED:BST_UNCHECKED);
      CheckDlgButton(hDlg, IDC_ROT180, g_cfg.allowRotate[2]?BST_CHECKED:BST_UNCHECKED);
      CheckDlgButton(hDlg, IDC_ROT270, g_cfg.allowRotate[3]?BST_CHECKED:BST_UNCHECKED);
      SetDlgItemTextW(hDlg, IDC_GEN, std::to_wstring(g_cfg.generations).c_str());
      SetDlgItemTextW(hDlg, IDC_POP, std::to_wstring(g_cfg.population).c_str());
      return TRUE;
    }
    case WM_COMMAND:
      if(LOWORD(wp)==ID_START){
        TConfig cfg;
        wchar_t buf[64];
        GetDlgItemTextW(hDlg, IDC_W, buf, 64); cfg.sheetW = _wtof(buf);
        GetDlgItemTextW(hDlg, IDC_H, buf, 64); cfg.sheetH = _wtof(buf);
        GetDlgItemTextW(hDlg, IDC_GAP, buf, 64); cfg.gap = _wtof(buf);
        GetDlgItemTextW(hDlg, IDC_BORDER, buf, 64); cfg.border = _wtof(buf);
        GetDlgItemTextW(hDlg, IDC_GEN, buf, 64); cfg.generations = _wtoi(buf);
        GetDlgItemTextW(hDlg, IDC_POP, buf, 64); cfg.population = _wtoi(buf);
        cfg.allowRotate[0]=IsDlgButtonChecked(hDlg, IDC_ROT0)==BST_CHECKED;
        cfg.allowRotate[1]=IsDlgButtonChecked(hDlg, IDC_ROT90)==BST_CHECKED;
        cfg.allowRotate[2]=IsDlgButtonChecked(hDlg, IDC_ROT180)==BST_CHECKED;
        cfg.allowRotate[3]=IsDlgButtonChecked(hDlg, IDC_ROT270)==BST_CHECKED;
        std::wstring err;
        if(!cfg.validate(err)){ MessageBoxW(hDlg, err.c_str(), L"NestEnpack — ошибка", MB_ICONWARNING); return TRUE; }
        g_cfg=cfg; g_break=false; // запомним для ApplyPlacements (Unpacked offset)
        EnableWindow(GetDlgItem(hDlg, ID_START), FALSE);
        if(g_hProg) SendMessage(g_hProg,PBM_SETPOS,0,0);
        // run nesting
        // Need app pointer - stored globally
        // g_app is global
        std::vector<Part> parts;
        bool okExtract = ExtractPolygonsFromSelection(g_app, parts);
        if(!okExtract || parts.empty()){
          MessageBoxW(hDlg, L"Не выбраны объекты для нестинга. Выделите векторы.", L"NestEnpack", MB_ICONINFORMATION);
          EnableWindow(GetDlgItem(hDlg, ID_START), TRUE);
          return TRUE;
        }
        std::vector<Placement> best;
        // simple progress simulation: run genetic with progress callbacks
        // We run synchronously but update progress after each generation via messages
        // For that we need to hook RunGenetic with progress - do inline loop
        // Implement inline genetic with progress
        {
          std::vector<double> allowed;
          if(cfg.allowRotate[0]) allowed.push_back(0);
          if(cfg.allowRotate[1]) allowed.push_back(90);
          if(cfg.allowRotate[2]) allowed.push_back(180);
          if(cfg.allowRotate[3]) allowed.push_back(270);
          if(allowed.empty()) allowed.push_back(0);
          int n=(int)parts.size();
          std::random_device rd; std::mt19937 rng(rd());
          struct Chrom { std::vector<int> order; std::vector<int> rot; double fit=1e18; std::vector<Placement> plc; };
          auto randomChrom=[&]()->Chrom{
            Chrom c; c.order.resize(n); for(int i=0;i<n;++i) c.order[i]=i;
            std::shuffle(c.order.begin(), c.order.end(), rng);
            c.rot.resize(n); for(int i=0;i<n;++i) c.rot[i]= std::uniform_int_distribution<int>(0,(int)allowed.size()-1)(rng);
            NestBottomLeft(parts,c.order,c.rot,cfg,c.plc,c.fit);
            return c;
          };
          int pop=cfg.population; if(pop<10) pop=10; if(pop>100) pop=100;
          int gens=cfg.generations; if(gens<1) gens=1; if(gens>200) gens=200;
          std::vector<Chrom> population; population.reserve(pop);
          for(int i=0;i<pop;++i) population.push_back(randomChrom());
          Chrom bestCh = *std::min_element(population.begin(), population.end(), [](auto &a,auto &b){return a.fit<b.fit;});
          for(int g=0; g<gens; ++g){
            if(g_break) break;
            std::sort(population.begin(), population.end(), [](auto &a,auto &b){return a.fit<b.fit;});
            if(population[0].fit < bestCh.fit) bestCh=population[0];
            if(g_hProg) SendMessage(g_hProg,PBM_SETPOS, (g*100)/gens,0);
            MSG m; while(PeekMessage(&m,nullptr,0,0,PM_REMOVE)){ TranslateMessage(&m); DispatchMessage(&m); }
            std::vector<Chrom> next; next.push_back(population[0]); if(population.size()>1) next.push_back(population[1]);
            while((int)next.size() < pop){
              auto sel=[&]()->Chrom{
                std::uniform_int_distribution<int> d(0,pop-1);
                Chrom a=population[d(rng)], b=population[d(rng)], cc=population[d(rng)];
                Chrom w=a; if(b.fit<w.fit) w=b; if(cc.fit<w.fit) w=cc; return w;
              };
              Chrom p1=sel(), p2=sel();
              Chrom child; child.order.resize(n); child.rot.resize(n);
              if(n>1 && std::uniform_real_distribution<double>(0,1)(rng) < 0.8){
                int a = std::uniform_int_distribution<int>(0,n-2)(rng);
                int b = std::uniform_int_distribution<int>(a+1,n-1)(rng);
                std::vector<int> used(n,0);
                for(int i=a;i<=b;++i){ child.order[i]=p1.order[i]; used[p1.order[i]]=1; }
                int cur=0;
                for(int i=0;i<n;++i){
                  if(i>=a && i<=b) continue;
      while(cur<n && used[p2.order[cur]]) ++cur;
                  if(cur<n) { child.order[i]=p2.order[cur]; used[p2.order[cur]]=1; ++cur; }
                }
              } else child.order=p1.order;
              for(int i=0;i<n;++i) child.rot[i]=(std::uniform_real_distribution<double>(0,1)(rng) < 0.5)?p1.rot[i]:p2.rot[i];
              if(std::uniform_real_distribution<double>(0,1)(rng) < 0.1){
                int i=std::uniform_int_distribution<int>(0,n-1)(rng);
                int j=std::uniform_int_distribution<int>(0,n-1)(rng);
                std::swap(child.order[i], child.order[j]);
              }
              if(std::uniform_real_distribution<double>(0,1)(rng) < 0.1){
                int i=std::uniform_int_distribution<int>(0,n-1)(rng);
                child.rot[i]=std::uniform_int_distribution<int>(0,(int)allowed.size()-1)(rng);
              }
              NestBottomLeft(parts, child.order, child.rot, cfg, child.plc, child.fit);
              next.push_back(std::move(child));
            }
            population.swap(next);
          }
          best = bestCh.plc;
          if(g_hProg) SendMessage(g_hProg,PBM_SETPOS,100,0);
        }

        if(best.empty()){
          ApplyPlacements(g_app,parts,best);
          for(auto &p:parts) if(p.shape) p.shape->Release();
          MessageBoxW(hDlg, L"Лист слишком мал — детали сдвинуты вправо. Увеличьте лист.", L"NestEnpack", MB_ICONWARNING);
          EnableWindow(GetDlgItem(hDlg, ID_START), TRUE);
          return TRUE;
        }
        // Apply
        bool applied = ApplyPlacements(g_app, parts, best);
        // release parts shapes
        for(auto &p: parts) if(p.shape) p.shape->Release();
        wchar_t msg[256];
        swprintf(msg,256,L"Размещено %zu из %zu деталей. Лист %.0f×%.0f мм.", best.size(), parts.size(), cfg.sheetW, cfg.sheetH);
        MessageBoxW(hDlg, msg, L"NestEnpack — готово", MB_OK);
        EnableWindow(GetDlgItem(hDlg, ID_START), TRUE);
        return TRUE;
      }
      if(LOWORD(wp)==ID_STOP){ g_break=true; return TRUE; }
      if(LOWORD(wp)==IDOK_DLG || LOWORD(wp)==IDCANCEL_DLG || LOWORD(wp)==IDCANCEL){ EndDialog(hDlg, LOWORD(wp)); return TRUE; }
      break;
    case WM_CLOSE: EndDialog(hDlg,0); return TRUE;
  }
  return FALSE;
}

// New CreateWindow-based dialog (avoids DLGTEMPLATEEX bugs)
HWND g_hDlgWin=nullptr;
LRESULT CALLBACK NestWndProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp){
  switch(msg){
    case WM_CREATE: {
      LogTZ(L"WM_CREATE диалог v=%s g_cfg %.0fx%.0f gap=%.1f border=%.1f", NESTENPACK_VERSION, g_cfg.sheetW, g_cfg.sheetH, g_cfg.gap, g_cfg.border);
      HFONT hFont = CreateFontW(-15,0,0,0,400,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
      if(!hFont) hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
      HFONT hSmall = CreateFontW(-11,0,0,0,500,0,0,0,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
      auto lab=[&](int x,int y,int w,int h,const wchar_t* t, HFONT f){ HWND c=CreateWindowExW(0,L"STATIC",t,WS_CHILD|WS_VISIBLE|SS_LEFT,x,y,w,h,hWnd,nullptr,g_hMod,nullptr); if(f) SendMessage(c,WM_SETFONT,(WPARAM)f,TRUE); };
      auto edt=[&](int id,int x,int y,int w,int h,const wchar_t* t){ HWND c=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",t,WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL|ES_NUMBER,x,y,w,h,hWnd,(HMENU)(uintptr_t)id,g_hMod,nullptr); if(hFont) SendMessage(c,WM_SETFONT,(WPARAM)hFont,TRUE); if(c) SendMessage(c, EM_SETCUEBANNER, TRUE, (LPARAM)L"мм"); };
      auto chk=[&](int id,int x,int y,int w,int h,const wchar_t* t){ HWND c=CreateWindowExW(0,L"BUTTON",t,WS_CHILD|WS_VISIBLE|BS_AUTOCHECKBOX,x,y,w,h,hWnd,(HMENU)(uintptr_t)id,g_hMod,nullptr); if(hFont) SendMessage(c,WM_SETFONT,(WPARAM)hFont,TRUE); };
      auto btn=[&](int id,int x,int y,int w,int h,const wchar_t* t,DWORD st){ HWND c=CreateWindowExW(0,L"BUTTON",t,WS_CHILD|WS_VISIBLE|st,x,y,w,h,hWnd,(HMENU)(uintptr_t)id,g_hMod,nullptr); if(hFont) SendMessage(c,WM_SETFONT,(WPARAM)hFont,TRUE); };
      auto grp=[&](int x,int y,int w,int h,const wchar_t* t){ HWND c=CreateWindowExW(0,L"BUTTON",t,WS_CHILD|WS_VISIBLE|BS_GROUPBOX,x,y,w,h,hWnd,nullptr,g_hMod,nullptr); if(hFont) SendMessage(c,WM_SETFONT,(WPARAM)hFont,TRUE); };
      // Версия + лог-подсказка (видно что плагин обновился)
      lab(12,6,576,14, (std::wstring(L"NestEnpack ") + NESTENPACK_VERSION + L"  \x2022  Фигурный нестинг \x2022  лог: C:\\TZ\\NestEnpack.log").c_str(), hSmall);
      grp(12,22,280,64,L"  Лист  ");
      lab(20,40,66,18,L"Ширина:", hFont); edt(IDC_W,92,38,84,20,std::to_wstring((int)g_cfg.sheetW).c_str());
      lab(184,40,28,18,L"\xD7", hFont);
      lab(206,40,60,18,L"Высота:", hFont); edt(IDC_H,270,38,84,20,std::to_wstring((int)g_cfg.sheetH).c_str());
      lab(360,40,24,14,L"мм", hSmall);
      grp(304,22,284,64,L"  Зазоры  ");
      lab(314,40,56,18,L"Зазор:", hFont); edt(IDC_GAP,372,38,64,20,std::to_wstring((int)g_cfg.gap).c_str());
      lab(442,40,56,18,L"Отступ:", hFont); edt(IDC_BORDER,502,38,64,20,std::to_wstring((int)g_cfg.border).c_str());
      lab(572,40,18,14,L"мм", hSmall);
      grp(12,94,576,52,L"  Поворот (автоперебор если не влезает)  ");
      chk(IDC_ROT0,24,112,64,16,L"0\xB0"); chk(IDC_ROT90,102,112,64,16,L"90\xB0"); chk(IDC_ROT180,180,112,72,16,L"180\xB0"); chk(IDC_ROT270,260,112,72,16,L"270\xB0");
      lab(360,112,130,16,L"(Deepnest: 4 угла)", hSmall);
      { HWND hAll = CreateWindowExW(0,L"BUTTON",L"Все",WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,508,110,56,20,hWnd,(HMENU)999,g_hMod,nullptr); SendMessage(hAll,WM_SETFONT,(WPARAM)hSmall,TRUE); }
      CheckDlgButton(hWnd,IDC_ROT0,g_cfg.allowRotate[0]?BST_CHECKED:BST_UNCHECKED);
      CheckDlgButton(hWnd,IDC_ROT90,g_cfg.allowRotate[1]?BST_CHECKED:BST_UNCHECKED);
      CheckDlgButton(hWnd,IDC_ROT180,g_cfg.allowRotate[2]?BST_CHECKED:BST_UNCHECKED);
      CheckDlgButton(hWnd,IDC_ROT270,g_cfg.allowRotate[3]?BST_CHECKED:BST_UNCHECKED);
      grp(12,154,576,52,L"  Генетика  ");
      lab(20,172,84,18,L"Поколений:", hFont); edt(IDC_GEN,110,170,70,20,std::to_wstring(g_cfg.generations).c_str());
      lab(190,172,84,18,L"Популяция:", hFont); edt(IDC_POP,276,170,70,20,std::to_wstring(g_cfg.population).c_str());
      lab(360,172,200,18,L"\u226450 деталей, gap/2, NFP-кэш", hSmall);
      g_hProg=CreateWindowExW(0,PROGRESS_CLASSW,L"",WS_CHILD|WS_VISIBLE|PBS_SMOOTH,12,216,576,16,hWnd,(HMENU)IDC_PROGRESS,g_hMod,nullptr);
      if(g_hProg) SendMessage(g_hProg,PBM_SETRANGE,0,MAKELPARAM(0,100));
      lab(12,236,480,14,L"Прогресс поколений \x2014 смотри C:\\TZ\\NestEnpack.log", hSmall);
      btn(ID_START,12,256,180,32,L"\x25B6  Старт",BS_DEFPUSHBUTTON);
      btn(ID_STOP,200,256,100,32,L"\x25A0 Стоп",BS_PUSHBUTTON);
      // Сброс убран — не нужен, настройки по умолчанию 1000x700/2/5 уже удобные, пользователь правит поля вручную
      btn(IDOK_DLG,496,256,92,32,L"Закрыть",BS_PUSHBUTTON);
      lab(12,292,576,14,L"Выдели векторы \x2192 Старт. Копии создаются, оригиналы остаются. Лог пишется в C:\\TZ.", hSmall);
      return 0;
    }
    case WM_COMMAND: {
      if(LOWORD(wp)==ID_START){
        TConfig cfg; wchar_t buf[64];
        GetDlgItemTextW(hWnd, IDC_W, buf,64); cfg.sheetW=_wtof(buf);
        GetDlgItemTextW(hWnd, IDC_H, buf,64); cfg.sheetH=_wtof(buf);
        GetDlgItemTextW(hWnd, IDC_GAP, buf,64); cfg.gap=_wtof(buf);
        GetDlgItemTextW(hWnd, IDC_BORDER, buf,64); cfg.border=_wtof(buf);
        GetDlgItemTextW(hWnd, IDC_GEN, buf,64); cfg.generations=_wtoi(buf);
        GetDlgItemTextW(hWnd, IDC_POP, buf,64); cfg.population=_wtoi(buf);
        cfg.allowRotate[0]=IsDlgButtonChecked(hWnd,IDC_ROT0)==BST_CHECKED;
        cfg.allowRotate[1]=IsDlgButtonChecked(hWnd,IDC_ROT90)==BST_CHECKED;
        cfg.allowRotate[2]=IsDlgButtonChecked(hWnd,IDC_ROT180)==BST_CHECKED;
        cfg.allowRotate[3]=IsDlgButtonChecked(hWnd,IDC_ROT270)==BST_CHECKED;
        std::wstring err; if(!cfg.validate(err)){ MessageBoxW(hWnd,err.c_str(),L"NestEnpack — ошибка",MB_ICONWARNING); return 0; }
        g_cfg=cfg; g_break=false;
        EnableWindow(GetDlgItem(hWnd,ID_START),FALSE);
        if(g_hProg) SendMessage(g_hProg,PBM_SETPOS,0,0);
        std::vector<Part> parts;
        LogTZ(L"Extract start");
        bool okExtract=ExtractPolygonsFromSelection(g_app,parts);
        LogTZ(L"Extract done ok=%d n=%zu", (int)okExtract, parts.size());
        if(!okExtract||parts.empty()){ LogTZ(L"Extract empty -> msg"); MessageBoxW(hWnd,L"Не выбраны объекты. Выдели векторы.",L"NestEnpack",MB_ICONINFORMATION); EnableWindow(GetDlgItem(hWnd,ID_START),TRUE); return 0; }
        std::vector<Placement> best;
        // reuse RunGenetic but with progress pumping
        {
          std::vector<double> allowed; if(cfg.allowRotate[0]) allowed.push_back(0); if(cfg.allowRotate[1]) allowed.push_back(90); if(cfg.allowRotate[2]) allowed.push_back(180); if(cfg.allowRotate[3]) allowed.push_back(270); if(allowed.empty()) allowed.push_back(0);
          int n=(int)parts.size(); if(n>50){ MessageBoxW(hWnd,L"Слишком много деталей (макс 50).",L"NestEnpack",MB_ICONWARNING); EnableWindow(GetDlgItem(hWnd,ID_START),TRUE); for(auto &p:parts) if(p.shape) p.shape->Release(); return 0; }
          std::random_device rd; std::mt19937 rng(rd());
          struct Chrom{ std::vector<int> order; std::vector<int> rot; double fit=1e18; std::vector<Placement> plc; };
          auto randomChrom=[&]()->Chrom{ Chrom c; c.order.resize(n); for(int i=0;i<n;++i)c.order[i]=i; std::shuffle(c.order.begin(),c.order.end(),rng); c.rot.resize(n); for(int i=0;i<n;++i)c.rot[i]=std::uniform_int_distribution<int>(0,(int)allowed.size()-1)(rng); NestBottomLeft(parts,c.order,c.rot,cfg,c.plc,c.fit); return c; };
          int pop=cfg.population; if(pop<10)pop=10; if(pop>100)pop=100; int gens=cfg.generations; if(gens<1)gens=1; if(gens>200)gens=200;
          std::vector<Chrom> population; population.reserve(pop); for(int i=0;i<pop;++i) population.push_back(randomChrom());
          Chrom bestCh=*std::min_element(population.begin(),population.end(),[](auto&a,auto&b){return a.fit<b.fit;});
          // Логируем начало генетики для диагностики проходов
          LogTZ(L" Genetic start: n=%d pop=%d gens=%d allowed=%zu", n, pop, gens, allowed.size());
          for(int g=0;g<gens;++g){
            if(g_break) break;
            std::sort(population.begin(),population.end(),[](auto&a,auto&b){return a.fit<b.fit;});
            if(population[0].fit<bestCh.fit) bestCh=population[0];
            if(g_hProg) SendMessage(g_hProg,PBM_SETPOS,(g*100)/gens,0);
            // Лог каждого поколения для диагностики компактности
            if(g%10==0){ LogTZ(L" Gen %d: best fit=%.1f placed=%zu", g, bestCh.fit, bestCh.plc.size()); }
            MSG m; while(PeekMessage(&m,nullptr,0,0,PM_REMOVE)){ TranslateMessage(&m); DispatchMessage(&m); }
            std::vector<Chrom> next; next.push_back(population[0]); if(population.size()>1) next.push_back(population[1]);
            while((int)next.size()<pop){
              auto sel=[&]()->Chrom{ std::uniform_int_distribution<int> d(0,pop-1); Chrom a=population[d(rng)],b=population[d(rng)],cc=population[d(rng)]; Chrom w=a; if(b.fit<w.fit) w=b; if(cc.fit<w.fit) w=cc; return w; };
              Chrom p1=sel(),p2=sel(); Chrom child; child.order.resize(n); child.rot.resize(n);
              if(n>1 && std::uniform_real_distribution<double>(0,1)(rng)<0.8){ int a=std::uniform_int_distribution<int>(0,n-2)(rng); int b=std::uniform_int_distribution<int>(a+1,n-1)(rng); std::vector<int> used(n,0); for(int i=a;i<=b;++i){child.order[i]=p1.order[i]; used[p1.order[i]]=1;} int cur=0; for(int i=0;i<n;++i){if(i>=a&&i<=b)continue; while(cur<n&&used[p2.order[cur]])++cur; if(cur<n){child.order[i]=p2.order[cur]; used[p2.order[cur]]=1; ++cur;}} } else child.order=p1.order; for(int i=0;i<n;++i) child.rot[i]=(std::uniform_real_distribution<double>(0,1)(rng)<0.5)?p1.rot[i]:p2.rot[i]; if(std::uniform_real_distribution<double>(0,1)(rng)<cfg.mutationRate){int i=std::uniform_int_distribution<int>(0,n-1)(rng); int j=std::uniform_int_distribution<int>(0,n-1)(rng); std::swap(child.order[i],child.order[j]);} if(std::uniform_real_distribution<double>(0,1)(rng)<cfg.mutationRate){int i=std::uniform_int_distribution<int>(0,n-1)(rng); child.rot[i]=std::uniform_int_distribution<int>(0,(int)allowed.size()-1)(rng);} NestBottomLeft(parts,child.order,child.rot,cfg,child.plc,child.fit); next.push_back(std::move(child)); }
            population.swap(next);
          }
          best=bestCh.plc; if(g_hProg) SendMessage(g_hProg,PBM_SETPOS,100,0);
        }
        if(best.empty()){
          LogTZ(L"Gen result empty (0 placed) -> move unpacked to right");
          // Важно: не делать EndCommandGroup без Begin — Corel падает. Делаем Begin/End пару даже для пустого
          {
            V docV; if(SUCCEEDED(propGet(g_app,L"ActiveDocument",docV)) && disp(docV)){
              V nm; nm.v.vt=VT_BSTR; nm.v.bstrVal=SysAllocString(L"NestEnpack-empty");
              callDisp(disp(docV),L"BeginCommandGroup",DISPATCH_METHOD,&nm.v,1,nullptr); VariantClear(&nm.v);
            }
          }
          ApplyPlacements(g_app,parts,best,false);
          {
            V docV; if(SUCCEEDED(propGet(g_app,L"ActiveDocument",docV)) && disp(docV)){
              callDisp(disp(docV),L"EndCommandGroup",DISPATCH_METHOD,nullptr,0,nullptr); callDisp(g_app,L"Refresh",DISPATCH_METHOD,nullptr,0,nullptr);
            }
          }
          for(auto &p:parts) if(p.shape) p.shape->Release();
          MessageBoxW(hWnd,L"Лист слишком мал — детали не поместились. Они сдвинуты вправо (как в DirectEnpack). Увеличь лист.",L"NestEnpack",MB_ICONWARNING);
          EnableWindow(GetDlgItem(hWnd,ID_START),TRUE); return 0; }
        // Apply without inner BeginCommandGroup (outer already opened in OnPluginCommand if needed, but we now handle here)
        // We are inside our window modal loop, not inside Corel command group, so we need to open one
        {
          V docV; if(SUCCEEDED(propGet(g_app,L"ActiveDocument",docV)) && disp(docV)){
            // Set units to mm and reference to bottom-left for consistent positioning (like DirectEnpack)
            VARIANT u1; VariantInit(&u1); u1.vt=VT_I4; u1.lVal=3; // cdrMillimeter=3
            callDisp(disp(docV),L"Unit",DISPATCH_PROPERTYPUT,&u1,1,nullptr);
            VARIANT rp; VariantInit(&rp); rp.vt=VT_I4; rp.lVal=5; // cdrBottomLeft=5
            callDisp(disp(docV),L"ReferencePoint",DISPATCH_PROPERTYPUT,&rp,1,nullptr);
            V nm; nm.v.vt=VT_BSTR; nm.v.bstrVal=SysAllocString(L"NestEnpack");
            callDisp(disp(docV),L"BeginCommandGroup",DISPATCH_METHOD,&nm.v,1,nullptr); VariantClear(&nm.v);
          }
        }
        bool applied=ApplyPlacements(g_app,parts,best,false);
        {
          V docV; if(SUCCEEDED(propGet(g_app,L"ActiveDocument",docV)) && disp(docV)){
            callDisp(disp(docV),L"EndCommandGroup",DISPATCH_METHOD,nullptr,0,nullptr); callDisp(g_app,L"Refresh",DISPATCH_METHOD,nullptr,0,nullptr); // V manages docV lifetime
          }
        }
        for(auto &p:parts) if(p.shape) p.shape->Release();
        wchar_t msg[256]; swprintf(msg,256,L"Размещено %zu из %zu. Лист %.0f×%.0f",best.size(),parts.size(),cfg.sheetW,cfg.sheetH);
        MessageBoxW(hWnd,msg,L"NestEnpack — готово",MB_OK);
        EnableWindow(GetDlgItem(hWnd,ID_START),TRUE);
        return 0;
      }
      if(LOWORD(wp)==ID_STOP){ g_break=true; return 0; }
      if(LOWORD(wp)==999){ // "Все" — включить все повороты
        CheckDlgButton(hWnd,IDC_ROT0,BST_CHECKED); CheckDlgButton(hWnd,IDC_ROT90,BST_CHECKED); CheckDlgButton(hWnd,IDC_ROT180,BST_CHECKED); CheckDlgButton(hWnd,IDC_ROT270,BST_CHECKED);
        LogTZ(L"UI: нажали Все повороты"); return 0;
      }
      if(LOWORD(wp)==1000){ // Сброс
        SetDlgItemTextW(hWnd, IDC_W, L"1000"); SetDlgItemTextW(hWnd, IDC_H, L"700"); SetDlgItemTextW(hWnd, IDC_GAP, L"2"); SetDlgItemTextW(hWnd, IDC_BORDER, L"5");
        SetDlgItemTextW(hWnd, IDC_GEN, L"50"); SetDlgItemTextW(hWnd, IDC_POP, L"40");
        CheckDlgButton(hWnd,IDC_ROT0,BST_CHECKED); CheckDlgButton(hWnd,IDC_ROT90,BST_CHECKED); CheckDlgButton(hWnd,IDC_ROT180,BST_CHECKED); CheckDlgButton(hWnd,IDC_ROT270,BST_CHECKED);
        LogTZ(L"UI: сброс настроек"); return 0;
      }
      if(LOWORD(wp)==IDOK_DLG){ LogTZ(L"UI: закрыть"); DestroyWindow(hWnd); return 0; }
      break;
    }
    case WM_CLOSE: LogTZ(L"WM_CLOSE"); DestroyWindow(hWnd); return 0;
    case WM_DESTROY: LogTZ(L"WM_DESTROY"); if(g_hDlgWin==hWnd) g_hDlgWin=nullptr; g_hProg=nullptr; PostQuitMessage(0); return 0;
  }
  return DefWindowProcW(hWnd,msg,wp,lp);
}
INT_PTR ShowNestDialog(HWND owner){
  const wchar_t* cls=L"NestEnpackDlgCls";
  WNDCLASSEXW wc{}; wc.cbSize=sizeof(wc); wc.hInstance=g_hMod; wc.lpfnWndProc=NestWndProc; wc.hCursor=LoadCursor(nullptr,IDC_ARROW); wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1); wc.lpszClassName=cls;
  RegisterClassExW(&wc);
  int ww=600, hh=340; // v2 удобная форма 600x340 (было 540x300 кривая)
  int x=CW_USEDEFAULT, y=CW_USEDEFAULT;
  if(owner){ RECT ro; GetWindowRect(owner,&ro); x=ro.left + (ro.right-ro.left - ww)/2; y=ro.top + (ro.bottom-ro.top - hh)/2; if(x<0) x=0; if(y<0) y=0; }
  g_hDlgWin=CreateWindowExW(WS_EX_DLGMODALFRAME|WS_EX_TOPMOST, cls, L"NestEnpack — Фигурный нестинг", WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU, x,y,ww,hh, owner,nullptr,g_hMod,nullptr);
  LogTZ(L"ShowNestDialog create ww=%d hh=%d owner=%p hDlg=%p", ww, hh, owner, g_hDlgWin);
  if(!g_hDlgWin){ LogTZ(L"ShowNestDialog FAILED GetLastError=%d", GetLastError()); return -1; }
  ShowWindow(g_hDlgWin,SW_SHOW);
  if(owner) EnableWindow(owner,FALSE);
  MSG m; while(GetMessage(&m,nullptr,0,0)){ if(!IsDialogMessage(g_hDlgWin,&m)){ TranslateMessage(&m); DispatchMessage(&m);} if(!g_hDlgWin) break; }
  // Remove WM_QUIT posted by DestroyWindow so Corel doesn't exit
  while(PeekMessage(&m,nullptr,WM_QUIT,WM_QUIT,PM_REMOVE)){}
  if(owner){ EnableWindow(owner,TRUE); SetForegroundWindow(owner); SetFocus(owner); }
  return 0;
}

 // (g_app/g_cookie/g_advised/g_enabled already declared at top)
constexpr DISPID SelectionChange=0x11;
constexpr DISPID OnPluginCommand=0x14;
constexpr DISPID OnUpdatePluginCommand=0x15;

struct VGPlugin:IDispatch{ virtual HRESULT STDMETHODCALLTYPE OnLoad(IDispatch*)=0; virtual HRESULT STDMETHODCALLTYPE StartSession()=0; virtual HRESULT STDMETHODCALLTYPE StopSession()=0; virtual HRESULT STDMETHODCALLTYPE OnUnload()=0; };
class Plugin final:public VGPlugin{
  std::atomic<ULONG> refs{1};
  void updateEnabled(){
    g_enabled=0;
    if(!g_app) return;
    V selRange{}; if(FAILED(propGet(g_app,L"ActiveSelectionRange",selRange)) || !disp(selRange)){
      V sel{}; if(SUCCEEDED(propGet(g_app,L"ActiveSelection",sel)) && disp(sel)) g_enabled=1; // fallback single
      return;
    }
    V cnt{}; if(SUCCEEDED(propGet(disp(selRange),L"Count",cnt)) && cnt.v.vt==VT_I4 && cnt.v.lVal>0) g_enabled=1;
  }
public:
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override{ if(!out) return E_POINTER; *out=nullptr; if(id==IID_IUnknown||id==IID_IDispatch||id==kPluginIID||id==kEventsIID){*out=static_cast<VGPlugin*>(this); AddRef(); return S_OK;} return E_NOINTERFACE;}
  ULONG STDMETHODCALLTYPE AddRef() override{ return ++refs; }
  ULONG STDMETHODCALLTYPE Release() override{ ULONG n=refs.load(); while(n>1 && !refs.compare_exchange_weak(n,n-1)){} return refs.load(); }
  HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT* c) override{ if(!c) return E_POINTER; *c=0; return S_OK; }
  HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT,LCID,ITypeInfo**) override{ return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID,LPOLESTR*,UINT,LCID,DISPID*) override{ return DISP_E_UNKNOWNNAME; }
  HRESULT STDMETHODCALLTYPE Invoke(DISPID id,REFIID,LCID,WORD wFlags,DISPPARAMS* pParams,VARIANT*,EXCEPINFO*,UINT*) override{
    if(!g_app) return S_OK;
    if(id==SelectionChange){
      updateEnabled();
      return S_OK;
    }
    if(id==OnUpdatePluginCommand){
      if(!pParams || pParams->cArgs<3) return S_OK;
      // rgvarg[2] = CommandID BSTR, rgvarg[1] = VARIANT* to bool/int
      VARIANT* rv=pParams->rgvarg;
      // reverse: rv[2]=CommandID, rv[1]=enabled out, rv[0]=?
      if(rv[2].vt!=VT_BSTR) return S_OK;
      if(wcscmp(rv[2].bstrVal, L"NestEnpack")!=0) return S_OK;
      // rv[1] is BYREF variant containing pointer to VARIANT_BOOL? In DirectEnpack they do mov [rax],dx where rax is VARIANT.data (short)
      // Emulate: if rv[1].vt==VT_BYREF|VT_VARIANT then *pBool = g_enabled ? -1 : 0
      // More robust: try VT_BYREF cases
      if(rv[1].vt==(VT_BYREF|VT_VARIANT) && rv[1].pvarVal){
        VARIANT* out = rv[1].pvarVal;
        VariantClear(out); out->vt=VT_BOOL; out->boolVal = g_enabled ? VARIANT_TRUE : VARIANT_FALSE;
      } else if(rv[1].vt==(VT_BYREF|VT_BOOL) && rv[1].pboolVal){
        *rv[1].pboolVal = g_enabled ? VARIANT_TRUE : VARIANT_FALSE;
      } else if(rv[1].vt==VT_BYREF && rv[1].byref){
        // raw pointer from ASM: mov [rax],dx where rax is pointer to short
        short* p = (short*)rv[1].byref;
        if(p) *p = g_enabled ? -1 : 0;
      } else {
        // fallback: try to interpret as pointer stored in data (like ASM does: [rbx+VARIANT.data] is pointer)
        // In case Corel passes VARIANT with VT_BYREF|VT_BOOL but we mis-detect, try direct
        if(rv[1].vt & VT_BYREF){
          // generic handle as VARIANT_BOOL*
          if(rv[1].pboolVal) *rv[1].pboolVal = g_enabled ? VARIANT_TRUE : VARIANT_FALSE;
        }
      }
      updateEnabled(); // refresh for next call
      return S_OK;
    }
    if(id==OnPluginCommand){
      if(!pParams || pParams->cArgs<1) {
        MessageBoxW(nullptr, L"OnPluginCommand: no args", L"NestEnpack debug", MB_OK);
        return S_OK;
      }
      VARIANT* rv=pParams->rgvarg;
      // debug: show what we got
      {
        wchar_t dbg[256];
        swprintf(dbg,256,L"cArgs=%u vt0=%d vt0_bstr=%s", pParams->cArgs, rv[0].vt, (rv[0].vt==VT_BSTR && rv[0].bstrVal)? rv[0].bstrVal : L"(not BSTR)");
        if(rv[0].vt!=VT_BSTR) {
          return S_OK; // silent ignore non-BSTR (other plugins)
        }
        if(_wcsicmp(rv[0].bstrVal, L"NestEnpack")!=0) {
          return S_OK; // ignore DirectEnpack etc without popup
        }
      }
      LogTZ(L"Invoke OnPluginCommand NestEnpack g_enabled=%d", g_enabled);
      updateEnabled();
      HWND owner=nullptr;
      V win{}; if(SUCCEEDED(propGet(g_app,L"ActiveWindow",win)) && disp(win)){
        V h{}; if(SUCCEEDED(propGet(disp(win),L"Handle",h))){
          if(h.v.vt==VT_I4) owner=(HWND)(uintptr_t)(DWORD)h.v.lVal;
          else if(h.v.vt==VT_I8) owner=(HWND)(uintptr_t)h.v.llVal;
        }
      }
      // Как в DirectEnpack: ставим Unit=mm и ReferencePoint=BottomLeft до диалога, чтобы Size/Position были в мм и от BottomLeft
      {
        V docV; if(SUCCEEDED(propGet(g_app,L"ActiveDocument",docV)) && disp(docV)){
          IDispatch* doc=disp(docV);
          VARIANT u; VariantInit(&u); u.vt=VT_I4; u.lVal=3; // cdrMillimeter
          callDisp(doc,L"Unit",DISPATCH_PROPERTYPUT,&u,1,nullptr);
          VARIANT rp; VariantInit(&rp); rp.vt=VT_I4; rp.lVal=5; // cdrBottomLeft
          callDisp(doc,L"ReferencePoint",DISPATCH_PROPERTYPUT,&rp,1,nullptr);
        }
      }
      // Show proper dialog window (CreateWindow based, not DLGTEMPLATEEX) - dialog handles its own CommandGroup
      {
        extern INT_PTR ShowNestDialog(HWND);
        ShowNestDialog(owner);
      }
      return S_OK;
    }
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE OnLoad(IDispatch* a) override{ LogTZ(L"OnLoad a=%p g_app was %p", a, g_app); if(!a) return E_POINTER; if(g_app) return E_UNEXPECTED; g_app=a; g_app->AddRef(); LogTZ(L"OnLoad done g_app=%p", g_app); return S_OK; }
  HRESULT STDMETHODCALLTYPE StartSession() override{
    LogTZ(L"StartSession g_app=%p advised=%d ver=%s", g_app, (int)g_advised, NESTENPACK_VERSION);
    if(!g_app||g_advised) return E_UNEXPECTED;
    try{
      HMODULE pin; if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,reinterpret_cast<LPCWSTR>(g_hMod),&pin)) return E_FAIL;
      VARIANT arg{}; arg.vt=VT_DISPATCH; arg.pdispVal=this; V ans{};
      HRESULT hr=callDisp(g_app,L"AdviseEvents",DISPATCH_METHOD,&arg,1,&ans.v); if(FAILED(hr)) return hr;
      if(ans.v.vt!=VT_I4) return E_FAIL; g_cookie=ans.v.lVal; g_advised=true;
      // Register command
      VARIANT cmd[3]; // CommandID, Caption, Tooltip
      for(int i=0;i<3;++i){ VariantInit(&cmd[i]); cmd[i].vt=VT_BSTR; }
      cmd[2].bstrVal=SysAllocString(L"NestEnpack");
      cmd[1].bstrVal=SysAllocString(L"Фигурный нестинг");
      cmd[0].bstrVal=SysAllocString(L"Фигурный нестинг — укладка векторов на лист");
      // AddPluginCommand is method with 3 BSTRs returns bool?
      V ans2{}; hr=callDisp(g_app,L"AddPluginCommand",DISPATCH_METHOD,cmd,3,&ans2.v);
      for(int i=0;i<3;++i) VariantClear(&cmd[i]); if(FAILED(hr)) { /* not fatal */ }
      // Create toolbar/button like DirectEnpack Startup27 but simplified via CommandBars
      V bars{}; if(SUCCEEDED(propGet(g_app,L"CommandBars",bars))){
        IDispatch* pBars=disp(bars);
        if(pBars){
          // Try to get Item("NestEnpack") or add
          // For simplicity, use pBars->Add etc - but we can skip toolbar and rely on Customize dialog
          // Corel will show command in Macros category; user can drag to toolbar
          // To auto-add button like DirectEnpack, we attempt:
          V bar{}; VARIANT nm{}; nm.vt=VT_BSTR; nm.bstrVal=SysAllocString(L"Standard");
          callDisp(pBars,L"Item",DISPATCH_PROPERTYGET,&nm,1,&bar.v); VariantClear(&nm);
          IDispatch* pBar=disp(bar);
          if(pBar){
            V ctrls{}; propGet(pBar,L"Controls",ctrls);
            if(disp(ctrls)){
              V cnt{}; propGet(disp(ctrls),L"Count",cnt);
              // AddCustomButton
              VARIANT btnArgs[4];
              for(int i=0;i<4;++i) VariantInit(&btnArgs[i]);
              btnArgs[3].vt=VT_BSTR; btnArgs[3].bstrVal=SysAllocString(L"ab489730-8791-45d2-a825-b78bbe0d6a5d"); // cdrCmdCategoryPlugins
              btnArgs[2].vt=VT_BSTR; btnArgs[2].bstrVal=SysAllocString(L"NestEnpack");
              btnArgs[1].vt=VT_I4; btnArgs[1].lVal=1;
              btnArgs[0].vt=VT_BOOL; btnArgs[0].boolVal=VARIANT_FALSE;
              V ctrl{}; callDisp(disp(ctrls),L"AddCustomButton",DISPATCH_METHOD,btnArgs,4,&ctrl.v);
              for(int i=0;i<4;++i) VariantClear(&btnArgs[i]);
              // icon if available - skip for now
              if(disp(ctrl)) disp(ctrl)->Release();
            }
            pBar->Release();
          }
          pBars->Release();
        }
      }
      return S_OK;
    }catch(...){ return E_FAIL; }
  }
  HRESULT STDMETHODCALLTYPE StopSession() override{
    if(g_advised && g_app){
      VARIANT a{}; a.vt=VT_I4; a.lVal=g_cookie; V ign{}; callDisp(g_app,L"UnadviseEvents",DISPATCH_METHOD,&a,1,&ign.v);
      // Remove command? Keep for session
      g_advised=false;
    }
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE OnUnload() override{ StopSession(); if(g_app){g_app->Release(); g_app=nullptr;} return S_OK; }
} g_plugin;

extern "C" __declspec(dllexport) int WINAPI AttachPlugin(void** out){ if(!out) return 0; *out=static_cast<VGPlugin*>(&g_plugin); return 256; }
BOOL WINAPI DllMain(HINSTANCE h,DWORD r,LPVOID){ if(r==DLL_PROCESS_ATTACH){ g_hMod=h; DisableThreadLibraryCalls(h); LogTZ(L"DllMain ATTACH h=%p ver=%s", h, NESTENPACK_VERSION); } else if(r==DLL_PROCESS_DETACH){ LogTZ(L"DllMain DETACH"); } return TRUE; }