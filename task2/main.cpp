#include <iostream>
#include <vector>
#include <algorithm>
#include <cmath>
#include <random>
#include <iomanip>
#include <string>
#include <stdexcept>
#include <omp.h>
#include <chrono>
#include <fstream>
#include <cstdlib>

using namespace std;

// монотонный таймер с высокой точностью для коротких замеров
double now() {
    return chrono::duration<double>(chrono::steady_clock::now().time_since_epoch()).count();
}

struct Point {
    double x, y;
};
// нижняя и верхняя цепочки идут слева направо (при одинаковом x — по y)
struct Hull {
    vector<Point> lower, upper;
};

// сначала сравниваем x, при равенстве сравниваем y
bool lessPoint(const Point& a, const Point& b) {
    return a.x < b.x || (a.x == b.x && a.y < b.y);
}
bool operator==(const Point& a, const Point& b) {
    return a.x == b.x && a.y == b.y;
}
// знак векторного произведения показывает направление поворота
long double cross(const Point& a, const Point& b, const Point& c) {
    return ((long double)b.x-a.x)*((long double)c.y-a.y)
         - ((long double)b.y-a.y)*((long double)c.x-a.x);
}
// проверяем, нужно ли сдвинуть конец опорной прямой
bool badTurn(const Point& a, const Point& b, const Point& c, bool lower) {
    return lower ? cross(a,b,c) <= 0 : cross(a,b,c) >= 0;
}

// ищем общую опорную прямую, переходя к соседним вершинам
// точки на одном ребре не считаем отдельными вершинами
vector<Point> mergeChain(const vector<Point>& L, const vector<Point>& R, bool lower) {
    size_t i = L.size() - 1;
    size_t j = 0;
    bool changed;
    do {
        changed = false;
        while (i > 0 && badTurn(L[i-1], L[i], R[j], lower)) {
            --i;
            changed = true;
        }
        while (j+1 < R.size() && badTurn(L[i], R[j], R[j+1], lower)) {
            ++j;
            changed = true;
        }
    } while (changed);
    // оставляем внешние участки обеих цепочек
    vector<Point> result;
    result.reserve(i+1+R.size()-j);
    result.insert(result.end(), L.begin(), L.begin()+i+1);
    result.insert(result.end(), R.begin()+j, R.end());
    return result;
}
// объединяем оболочки по нижней и верхней опорным прямым
Hull mergeHulls(const Hull& L, const Hull& R) {
    return {mergeChain(L.lower,R.lower,true), mergeChain(L.upper,R.upper,false)};
}

Hull convexHull(const vector<Point>& points, size_t left, size_t right, int budget) {
    // базовый случай: одна или две точки
    if (right-left <= 2) {
        vector<Point> v(points.begin()+left, points.begin()+right);
        return {v,v};
    }
    // делим по индексу, чтобы не потерять точки с одинаковым x
    size_t mid = left + (right - left) / 2;
    Hull L, R;
    // для маленьких частей не создаем таски, чтобы не тратить время на их запуск
    if (budget > 1 && right-left >= 4096) {
        #pragma omp task shared(L,points) firstprivate(left,mid,budget)
        L = convexHull(points,left,mid,budget/2);
        #pragma omp task shared(R,points) firstprivate(mid,right,budget)
        R = convexHull(points,mid,right,budget-budget/2);
        // ждем обе задачи перед объединением оболочек
        #pragma omp taskwait
    } else {
        L = convexHull(points,left,mid,1);
        R = convexHull(points,mid,right,1);
    }
    return mergeHulls(L,R);
}
vector<Point> parallelHull(vector<Point>& points, int threads, int& actual) {
    // сортируем один раз перед рекурсией
    sort(points.begin(), points.end(), lessPoint);
    points.erase(unique(points.begin(),points.end()),points.end());
    Hull h;
    if (threads == 1) {
        actual = 1;
        h = convexHull(points,0,points.size(),1);
    } else {
        // создаем группу потоков, рекурсию запускает один из них
        #pragma omp parallel num_threads(threads)
        {
            #pragma omp single
            {
                actual = omp_get_num_threads();
                h = convexHull(points,0,points.size(),actual);
            }
        }
    }
    // обходим нижнюю цепочку слева направо, верхнюю — обратно, без повторения концов
    for (size_t k=h.upper.size(); k>2; --k)
        h.lower.push_back(h.upper[k-2]);
    return h.lower;
}

// генерируем три вида данных: случайные точки, окружность и сетку
vector<Point> generatePoints(size_t n, int type) {
    vector<Point> p(n);
    mt19937 gen(42); // фиксируем seed для повторяемости экспериментов
    uniform_real_distribution<double> dist(-1000,1000);
    size_t side = (size_t)ceil(sqrt((double)n));
    for (size_t i=0;i<n;++i) {
        if (type==0) p[i]={dist(gen),dist(gen)};
        else if (type==1) {
            double a=2*acos(-1.0)*i/n;
            p[i]={1000*cos(a),1000*sin(a)};
        } else p[i]={(double)(i%side),(double)(i/side)};
    }
    shuffle(p.begin(),p.end(),gen);
    return p;
}

// сохраняем рисунок оболочки, синие точки — исходные, красная линия — граница
void visualize(const vector<Point>& p, const vector<Point>& h) {
    ofstream out("hull.svg");
    if (!out) throw runtime_error("Cannot create hull.svg");
    double xmin=p[0].x, xmax=xmin, ymin=p[0].y, ymax=ymin;
    for (auto v:p) {
        xmin=min(xmin,v.x); xmax=max(xmax,v.x);
        ymin=min(ymin,v.y); ymax=max(ymax,v.y);
    }
    double scale=500/max({xmax-xmin,ymax-ymin,1e-100});
    auto X=[&](Point v){return 50+(v.x-xmin)*scale;};
    auto Y=[&](Point v){return 550-(v.y-ymin)*scale;};
    out << "<svg xmlns='http://www.w3.org/2000/svg' width='600' height='600'>"
        << "<rect width='600' height='600' fill='white'/>";
    // для больших наборов рисуем только часть исходных точек
    size_t step=max(size_t(1),(p.size()+9999)/10000);
    for (size_t i=0;i<p.size();i+=step)
        out << "<circle cx='"<<X(p[i])<<"' cy='"<<Y(p[i])<<"' r='3' fill='steelblue'/>";
    out << "<polyline fill='none' stroke='red' stroke-width='2' points='";
    for (auto v:h) out << X(v)<<","<<Y(v)<<" ";
    out << X(h[0])<<","<<Y(h[0])<<"'/>";
    out << "<circle cx='"<<X(h[0])<<"' cy='"<<Y(h[0])<<"' r='3' fill='red'/>";
    out << "</svg>";
    out.close();
    cerr << "Visualization: hull.svg\n";
#ifdef _WIN32
    system("start hull.svg");
#endif
}

// проверяем зависимость времени от числа точек и потоков
void benchmark(int maxN) {
    vector<int> sizes={1000,10000,100000,1000000};
    sizes.erase(remove_if(sizes.begin(),sizes.end(),[&](int n){return n>maxN;}),sizes.end());
    if(sizes.empty() || sizes.back()!=maxN)sizes.push_back(maxN);
    vector<int> threads={1};
    for(int t:{2,4,8})if(t<=omp_get_num_procs())threads.push_back(t);
    const string names[]={"random","circle","grid"};
    for(int type=0;type<3;++type){
        for(int n:sizes){
            auto original=generatePoints(n,type);
            vector<Point> reference;
            double baseline=0;
            for(int t:threads){
                double total = 0;
                int actual = 1;
                // повторяем замер пять раз на одинаковых данных
                for(int rep=0;rep<5;++rep){
                    auto points=original; // копируем точки до начала замера
                    double start=now();
                    auto h=parallelHull(points,t,actual);
                    total+=now()-start;
                    if(actual!=t)throw runtime_error("OpenMP supplied fewer threads than requested");
                    // сравниваем результат с последовательной версией
                    if(t==1&&rep==0)reference=h;
                    if(h!=reference)throw runtime_error("Different hull for the same input");
                }
                double time=total/5;
                if(t==1)baseline=time;
                if(time<=0) throw runtime_error("Timer resolution too low");
                // ускорение = t1 / tp, эффективность = ускорение / p
                double s = baseline / time;
                double e = s / t;
                cout<<names[type]<<" N="<<n<<" p="<<t<<" T="<<time<<" S="<<s<<" E="<<e<<endl;
            }
        }
    }
}

int main(int argc,char* argv[]) {
    try {
        omp_set_dynamic(0);
        ios::sync_with_stdio(false);
        cin.tie(nullptr);
        // режим экспериментов запускается аргументом bench
        if(argc>1 && string(argv[1])=="bench") {
            int n=argc>2?stoi(argv[2]):1000000;
            if(n<1||n>100000000)throw runtime_error("Invalid N");
            benchmark(n);
            return 0;
        }
        int threads=argc>1?stoi(argv[1]):omp_get_max_threads();
        if(threads<1||threads>256)throw runtime_error("Invalid thread count");
        size_t n;
        if(!(cin>>n)||n<1||n>100000000)throw runtime_error("Invalid N");
        vector<Point> points(n);
        for(auto& p:points)if(!(cin>>p.x>>p.y)||!isfinite(p.x)||!isfinite(p.y))throw runtime_error("Invalid point");
        int actual;
        double start=now();
        auto h=parallelHull(points,threads,actual);
        double elapsed=now()-start;
        // выводим вершины по формату задания, рисунок и время отдельно
        cout<<setprecision(17)<<h.size()<<'\n';
        for(auto p:h)cout<<p.x<<' '<<p.y<<'\n';
        cerr<<"Threads: "<<actual<<", time: "<<elapsed<<" s\n";
        visualize(points,h);
    } catch (const exception& e) {
        cerr << e.what() << '\n';
        return 1;
    }
}
