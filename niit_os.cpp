
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <memory>
#include <pthread.h>
#include <semaphore.h>
#include <sstream>
#include <string>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace std;
using Clock = chrono::steady_clock;

struct Job {
    string pid;
    int arrival{}, burst{}, priority{}, memory{}, track{};
};

struct PCB {
    Job job;
    int remaining{}, ct{-1}, tat{}, wt{};
    string state{"NEW"};
};

struct Segment {
    int start, end;
    string pid;
};

vector<Job> readJobs(const string& path="inputs/jobs.txt") {
    ifstream in(path);
    if (!in) throw runtime_error("Cannot open " + path);

    int n;
    if (!(in>>n) || n<1 || n>1000)
        throw runtime_error("Invalid job count in " + path);

    vector<Job> v;
    string id;
    int a,b,p,m,d;

    for(int i=0;i<n;i++) {
        if(!(in>>id>>a>>b>>p>>m>>d) || id.empty() || a<0 || b<=0 || p<0 || m<=0 || d<0 || d>199)
            throw runtime_error("Invalid job record in " + path);

        v.push_back({id,a,b,p,m,d});
    }

    string extra;
    if(in>>extra)
        throw runtime_error("Unexpected extra data in " + path);

    return v;
}

class Scheduler {
public:
    virtual ~Scheduler()=default;
    virtual string name() const=0;
    virtual vector<Segment> run(const vector<Job>&)=0;
};

static void finishMetrics(
    const vector<Job>& jobs,
    const vector<Segment>& g,
    vector<PCB>& pcbs,
    int& switches
) {
    for(auto& p:pcbs) {
        p.remaining=p.job.burst;
        p.ct=-1;
        p.state="NEW";
    }

    for(const auto& s:g) {
        if(s.pid!="IDLE") {
            auto it=find_if(pcbs.begin(),pcbs.end(),[&](const PCB& p) {
                return p.job.pid==s.pid;
            });

            if(it!=pcbs.end())
                it->ct=s.end;
        }
    }

    for(auto& p:pcbs) {
        p.tat=p.ct-p.job.arrival;
        p.wt=p.tat-p.job.burst;
        p.state="TERMINATED";
    }

    switches=0;
    string last;

    for(const auto& s:g) {
        if(s.pid!="IDLE") {
            if(!last.empty() && last!=s.pid)
                ++switches;

            last=s.pid;
        }
    }

    (void)jobs;
}

vector<Segment> nonPreemptive(const vector<Job>& jobs, const string& mode) {
    int n=(int)jobs.size(), done=0,t=0;
    vector<bool> used(n,false);
    vector<Segment> g;

    while(done<n) {
        int best=-1;

        for(int i=0;i<n;i++) {
            if(!used[i] && jobs[i].arrival<=t) {
                if(best<0)
                    best=i;
                else {
                    auto key=[&](int x) {
                        if(mode=="FCFS")
                            return tuple<int,int,int>(jobs[x].arrival,0,x);

                        if(mode=="SJF")
                            return tuple<int,int,int>(jobs[x].burst,jobs[x].arrival,x);

                        if(mode=="LJF")
                            return tuple<int,int,int>(-jobs[x].burst,jobs[x].arrival,x);

                        return tuple<int,int,int>(jobs[x].priority,jobs[x].arrival,x);
                    };

                    if(key(i)<key(best))
                        best=i;
                }
            }
        }

        if(best<0) {
            int next=INT_MAX;

            for(int i=0;i<n;i++)
                if(!used[i])
                    next=min(next,jobs[i].arrival);

            if(t<next)
                g.push_back({t,next,"IDLE"});

            t=next;
            continue;
        }

        g.push_back({t,t+jobs[best].burst,jobs[best].pid});
        t+=jobs[best].burst;
        used[best]=true;
        done++;
    }

    return g;
}

vector<Segment> priorityPreemptive(const vector<Job>& jobs) {
    vector<Segment> g;
    vector<int> rem;

    for(auto& j:jobs)
        rem.push_back(j.burst);

    int done=0,t=0,n=(int)jobs.size();

    while(done<n) {
        int b=-1;

        for(int i=0;i<n;i++) {
            if(rem[i]>0 && jobs[i].arrival<=t &&
               (b<0 || tie(jobs[i].priority,jobs[i].pid)<tie(jobs[b].priority,jobs[b].pid)))
                b=i;
        }

        if(b<0) {
            int nx=INT_MAX;

            for(int i=0;i<n;i++)
                if(rem[i]>0)
                    nx=min(nx,jobs[i].arrival);

            g.push_back({t,nx,"IDLE"});
            t=nx;
            continue;
        }

        if(!g.empty() && g.back().pid==jobs[b].pid)
            g.back().end++;
        else
            g.push_back({t,t+1,jobs[b].pid});

        rem[b]--;
        t++;

        if(rem[b]==0)
            done++;
    }

    return g;
}

vector<Segment> rr(const vector<Job>& jobs,int q) {
    if(q<=0)
        throw runtime_error("Round Robin quantum must be positive");

    vector<int> rem;

    for(auto& j:jobs)
        rem.push_back(j.burst);

    vector<int> order(jobs.size());

    for(int i=0;i<(int)jobs.size();i++)
        order[i]=i;

    sort(order.begin(),order.end(),[&](int a,int b) {
        return tie(jobs[a].arrival,jobs[a].pid)<tie(jobs[b].arrival,jobs[b].pid);
    });

    vector<int> ready;
    vector<Segment> g;
    int t=0,k=0,done=0;

    while(done<(int)jobs.size()) {
        while(k<(int)order.size() && jobs[order[k]].arrival<=t)
            ready.push_back(order[k++]);

        if(ready.empty()) {
            int nx=jobs[order[k]].arrival;
            g.push_back({t,nx,"IDLE"});
            t=nx;
            continue;
        }

        int i=ready.front();
        ready.erase(ready.begin());

        int run=min(q,rem[i]);

        for(int z=0;z<run;z++) {
            if(!g.empty() && g.back().pid==jobs[i].pid)
                g.back().end++;
            else
                g.push_back({t,t+1,jobs[i].pid});

            t++;
            rem[i]--;

            while(k<(int)order.size() && jobs[order[k]].arrival<=t)
                ready.push_back(order[k++]);
        }

        if(rem[i])
            ready.push_back(i);
        else
            done++;
    }

    return g;
}

vector<Segment> lrtf(const vector<Job>& jobs) {
    vector<int> rem;

    for(auto& j:jobs)
        rem.push_back(j.burst);

    vector<Segment> g;
    int done=0,t=0,n=(int)jobs.size();

    while(done<n) {
        int b=-1;

        for(int i=0;i<n;i++) {
            if(rem[i]>0 && jobs[i].arrival<=t &&
               (b<0 || rem[i]>rem[b] ||
                (rem[i]==rem[b] && jobs[i].pid<jobs[b].pid)))
                b=i;
        }

        if(b<0) {
            int nx=INT_MAX;

            for(int i=0;i<n;i++)
                if(rem[i]>0)
                    nx=min(nx,jobs[i].arrival);

            g.push_back({t,nx,"IDLE"});
            t=nx;
            continue;
        }

        if(!g.empty() && g.back().pid==jobs[b].pid)
            g.back().end++;
        else
            g.push_back({t,t+1,jobs[b].pid});

        rem[b]--;
        t++;

        if(rem[b]==0)
            done++;
    }

    return g;
}

class FCFSScheduler : public Scheduler {
public:
    string name() const override {
        return "FCFS";
    }

    vector<Segment> run(const vector<Job>&j) override {
        return nonPreemptive(j,"FCFS");
    }
};

class SJFScheduler : public Scheduler {
public:
    string name() const override {
        return "SJF";
    }

    vector<Segment> run(const vector<Job>&j) override {
        return nonPreemptive(j,"SJF");
    }
};

class PriorityScheduler : public Scheduler {
public:
    string name() const override {
        return "Priority (Preemptive)";
    }

    vector<Segment> run(const vector<Job>&j) override {
        return priorityPreemptive(j);
    }
};

class RoundRobinScheduler : public Scheduler {
    int quantum;

public:
    explicit RoundRobinScheduler(int q):quantum(q){}

    string name() const override {
        return "Round Robin (q=3)";
    }

    vector<Segment> run(const vector<Job>&j) override {
        return rr(j,quantum);
    }
};

class LJFScheduler : public Scheduler {
public:
    string name() const override {
        return "LJF";
    }

    vector<Segment> run(const vector<Job>&j) override {
        return nonPreemptive(j,"LJF");
    }
};

class LRTFScheduler : public Scheduler {
public:
    string name() const override {
        return "LRTF";
    }

    vector<Segment> run(const vector<Job>&j) override {
        return lrtf(j);
    }
};

void printSchedule(
    const vector<Job>& jobs,
    const string& name,
    const vector<Segment>& g,
    double& avgWT,
    int& sw
) {
    vector<PCB> p;

    for(auto& j:jobs)
        p.push_back({j,j.burst});

    finishMetrics(jobs,g,p,sw);

    cout<<"\n=== "<<name<<" ===\nGantt: ";

    for(auto&s:g)
        cout<<"["<<s.start<<"-"<<s.end<<" "<<s.pid<<"] ";

    cout<<"\n";
    cout<<left<<setw(8)<<"PID"<<setw(8)<<"CT"<<setw(8)<<"TAT"<<setw(8)<<"WT"<<"\n";

    double a=0;

    for(auto&x:p) {
        cout<<left<<setw(8)<<x.job.pid<<setw(8)<<x.ct<<setw(8)<<x.tat<<setw(8)<<x.wt<<"\n";
        a+=x.wt;
    }

    avgWT=a/p.size();

    cout<<fixed<<setprecision(2)<<"Average Waiting Time: "<<avgWT
        <<"\nAverage Turnaround Time: ";

    double tat=0;

    for(auto&x:p)
        tat+=x.tat;

    cout<<tat/p.size()<<"\nContext switches: "<<sw<<"\n";
}

void processModule(const vector<Job>& jobs) {
    vector<unique_ptr<Scheduler>> schedulers;

    schedulers.push_back(make_unique<FCFSScheduler>());
    schedulers.push_back(make_unique<SJFScheduler>());
    schedulers.push_back(make_unique<PriorityScheduler>());
    schedulers.push_back(make_unique<RoundRobinScheduler>(3));
    schedulers.push_back(make_unique<LJFScheduler>());
    schedulers.push_back(make_unique<LRTFScheduler>());

    double best=1e99;
    string winner;

    cout<<"\nPROCESS MANAGEMENT / CPU SCHEDULING\n";
    cout<<left<<setw(27)<<"Algorithm"<<setw(18)<<"Avg WT"<<"Switches\n";

    vector<tuple<string,double,int>> rows;

    for(auto& scheduler:schedulers) {
        auto g=scheduler->run(jobs);
        double avg;
        int sw;

        printSchedule(jobs,scheduler->name(),g,avg,sw);
        rows.push_back({scheduler->name(),avg,sw});

        if(avg<best) {
            best=avg;
            winner=scheduler->name();
        }
    }

    cout<<"\nCOMPARISON\n"
        <<left<<setw(27)<<"Algorithm"<<setw(18)<<"Avg WT"<<"Switches\n";

    for(auto&x:rows)
        cout<<left<<setw(27)<<get<0>(x)<<setw(18)<<fixed<<setprecision(2)
            <<get<1>(x)<<get<2>(x)<<"\n";

    cout<<"Recommended: "<<winner<<" (lowest average waiting time).\n";

    cout<<"Starvation risk: SJF, preemptive Priority and LRTF can postpone long/low-priority jobs; FCFS, RR and LJF do not inherently starve jobs under finite workloads.\n";

    cout<<"\nREAL CHILD PROCESS DEMONSTRATION\n";

    for(const auto&j:jobs) {
        pid_t pid=fork();

        if(pid<0) {
            cerr<<"fork failed for "<<j.pid<<": "<<strerror(errno)<<"\n";
            continue;
        }

        if(pid==0)
            _exit(getpid()%256);

        int status=0;
        pid_t r=waitpid(pid,&status,0);

        auto ms=chrono::duration_cast<chrono::milliseconds>(
            Clock::now().time_since_epoch()
        ).count();

        if(r<0)
            cerr<<"waitpid failed: "<<strerror(errno)<<"\n";
        else
            cout<<"Child for "<<j.pid<<": OS PID="<<pid
                <<", exit status="<<(WIFEXITED(status)?WEXITSTATUS(status):-1)
                <<", termination tick(ms)="<<ms<<"\n";
    }

    cout<<"Note: POSIX exit status carries only 8 bits; child returns OS PID modulo 256. All children are reaped with waitpid.\n";
}

// Bounded producer-consumer queue.
struct Buffer {
    vector<int> q;
    size_t cap=3;
    sem_t empty{},full{};
    pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
    int next=0,total=0;
};

void* producer(void* arg) {
    auto*b=(Buffer*)arg;

    while(true) {
        int id;

        pthread_mutex_lock(&b->mutex);
        id=b->next++;
        pthread_mutex_unlock(&b->mutex);

        if(id>=b->total)
            break;

        sem_wait(&b->empty);

        pthread_mutex_lock(&b->mutex);
        b->q.push_back(id);
        cout<<"Submitter produced job "<<id+1<<"\n";
        pthread_mutex_unlock(&b->mutex);

        sem_post(&b->full);
    }

    return nullptr;
}

void* consumer(void* arg) {
    auto*b=(Buffer*)arg;

    while(true) {
        sem_wait(&b->full);

        pthread_mutex_lock(&b->mutex);

        if(b->q.empty()) {
            pthread_mutex_unlock(&b->mutex);
            sem_post(&b->empty);
            break;
        }

        int id=b->q.front();
        b->q.erase(b->q.begin());

        bool stop=(id<0);

        if(stop)
            cout<<"Dispatcher received shutdown sentinel\n";
        else
            cout<<"Dispatcher consumed job "<<id+1<<"\n";

        pthread_mutex_unlock(&b->mutex);
        sem_post(&b->empty);

        if(stop)
            break;
    }

    return nullptr;
}

// Fair reader-writer lock: turnstile prevents readers overtaking queued writers.
pthread_mutex_t rw_resource=PTHREAD_MUTEX_INITIALIZER,
                rw_readers=PTHREAD_MUTEX_INITIALIZER,
                rw_turnstile=PTHREAD_MUTEX_INITIALIZER;

int reader_count=0, shared_version=0;
vector<string> systemProcessTable={"P0","P1","P2","P3","P4"};

void* monitorReader(void* arg) {
    int id=*(int*)arg;

    for(int i=0;i<2;i++) {
        pthread_mutex_lock(&rw_turnstile);
        pthread_mutex_lock(&rw_readers);

        reader_count++;

        if(reader_count==1)
            pthread_mutex_lock(&rw_resource);

        pthread_mutex_unlock(&rw_readers);
        pthread_mutex_unlock(&rw_turnstile);

        auto now=chrono::system_clock::to_time_t(chrono::system_clock::now());

        cout<<put_time(localtime(&now),"%H:%M:%S")
            <<" Monitor-"<<id<<" reads process table (version "
            <<shared_version<<", entries="<<systemProcessTable.size()<<")\n";

        this_thread::sleep_for(chrono::milliseconds(8));

        pthread_mutex_lock(&rw_readers);
        reader_count--;

        if(reader_count==0)
            pthread_mutex_unlock(&rw_resource);

        pthread_mutex_unlock(&rw_readers);

        this_thread::sleep_for(chrono::milliseconds(3));
    }

    return nullptr;
}

void* kernelWriter(void*) {
    for(int i=0;i<3;i++) {
        pthread_mutex_lock(&rw_turnstile);
        pthread_mutex_lock(&rw_resource);
        pthread_mutex_unlock(&rw_turnstile);

        ++shared_version;
        systemProcessTable.push_back("KERNEL_UPDATE_"+to_string(shared_version));

        auto now=chrono::system_clock::to_time_t(chrono::system_clock::now());

        cout<<put_time(localtime(&now),"%H:%M:%S")
            <<" Kernel-WRITER updates version to "<<shared_version<<"\n";

        this_thread::sleep_for(chrono::milliseconds(10));

        pthread_mutex_unlock(&rw_resource);
    }

    return nullptr;
}

long long raceCounter=0;
pthread_mutex_t counterMutex=PTHREAD_MUTEX_INITIALIZER;
bool protectCounter=false;

void* increment(void*) {
    for(int i=0;i<100000;i++) {
        if(protectCounter)
            pthread_mutex_lock(&counterMutex);

        raceCounter++;

        if(protectCounter)
            pthread_mutex_unlock(&counterMutex);
    }

    return nullptr;
}

void threadModule(const vector<Job>& jobs) {
    cout<<"\nMULTITHREADING AND SYNCHRONIZATION\nProducer-consumer (3 submitters, 2 dispatchers, capacity 3):\n";

    Buffer b;
    b.total=(int)jobs.size();

    sem_init(&b.empty,0,3);
    sem_init(&b.full,0,0);

    pthread_t ps[3],cs[2];

    for(auto&x:ps)
        pthread_create(&x,nullptr,producer,&b);

    for(auto&x:cs)
        pthread_create(&x,nullptr,consumer,&b);

    for(auto x:ps)
        pthread_join(x,nullptr);

    for(int i=0;i<2;i++) {
        sem_wait(&b.empty);

        pthread_mutex_lock(&b.mutex);
        b.q.push_back(-1);
        pthread_mutex_unlock(&b.mutex);

        sem_post(&b.full);
    }

    for(auto x:cs)
        pthread_join(x,nullptr);

    sem_destroy(&b.empty);
    sem_destroy(&b.full);
    pthread_mutex_destroy(&b.mutex);

    cout<<"Producer-consumer shutdown complete.\n\nReader-writer log (3 monitors, 1 writer):\n";

    pthread_t readers[3],writer;
    int ids[3]={1,2,3};

    for(int i=0;i<3;i++)
        pthread_create(&readers[i],nullptr,monitorReader,&ids[i]);

    pthread_create(&writer,nullptr,kernelWriter,nullptr);

    for(auto x:readers)
        pthread_join(x,nullptr);

    pthread_join(writer,nullptr);

    cout<<"\nRace-condition demonstration (expected 400000):\n";

    for(int mode=0;mode<2;mode++) {
        raceCounter=0;
        protectCounter=(mode==1);

        pthread_t ts[4];

        for(auto&x:ts)
            pthread_create(&x,nullptr,increment,nullptr);

        for(auto x:ts)
            pthread_join(x,nullptr);

        cout<<(protectCounter?"With mutex":"Without protection")
            <<": expected=400000, actual="<<raceCounter<<"\n";
    }

    pthread_mutex_destroy(&counterMutex);
}

using Vec=array<int,3>;

struct ResourceState {
    vector<string> ids;
    vector<Vec> alloc,claim,request;
    Vec avail{};
};

bool leq(Vec a,Vec b) {
    for(int i=0;i<3;i++)
        if(a[i]>b[i])
            return false;

    return true;
}

Vec add(Vec a,Vec b) {
    for(int i=0;i<3;i++)
        a[i]+=b[i];

    return a;
}

Vec sub(Vec a,Vec b) {
    for(int i=0;i<3;i++)
        a[i]-=b[i];

    return a;
}

int units(Vec a) {
    return a[0]+a[1]+a[2];
}

ResourceState readBanker(const string&path,bool detection) {
    ifstream in(path);

    if(!in)
        throw runtime_error("Cannot open "+path);

    int r,n;

    if(!(in>>r>>n)||r!=3||n<1||n>100)
        throw runtime_error("Invalid resource/process dimensions in "+path);

    Vec total;

    for(int&x:total)
        if(!(in>>x)||x<0)
            throw runtime_error("Invalid total resources");

    ResourceState s;

    for(int&x:s.avail)
        if(!(in>>x)||x<0)
            throw runtime_error("Invalid available resources");

    for(int i=0;i<n;i++) {
        string id;
        Vec a{},c{};

        if(!(in>>id))
            throw runtime_error("Missing process");

        for(int&x:a)
            if(!(in>>x)||x<0)
                throw runtime_error("Invalid allocation");

        for(int&x:c)
            if(!(in>>x)||x<0)
                throw runtime_error("Invalid claim/request");

        s.ids.push_back(id);
        s.alloc.push_back(a);

        if(detection)
            s.request.push_back(c);
        else
            s.claim.push_back(c);
    }

    if(!detection) {
        int k;

        if(!(in>>k)||k<0||k>100)
            throw runtime_error("Invalid request count");

        for(int i=0;i<k;i++) {
            string id;
            Vec v{};

            if(!(in>>id))
                throw runtime_error("Missing request process");

            for(int&x:v)
                if(!(in>>x)||x<0)
                    throw runtime_error("Invalid request vector");

            (void)id;
        }
    }

    return s;
}

vector<int> safety(const ResourceState&s) {
    Vec work=s.avail;
    vector<bool> done(s.ids.size());
    vector<int> seq;

    bool changed=true;

    while(changed) {
        changed=false;

        for(int i=0;i<(int)s.ids.size();i++) {
            if(!done[i]) {
                Vec need=sub(s.claim[i],s.alloc[i]);

                if(leq(need,work)) {
                    work=add(work,s.alloc[i]);
                    done[i]=true;
                    seq.push_back(i);
                    changed=true;
                }
            }
        }
    }

    if(seq.size()!=s.ids.size())
        return {};

    return seq;
}

vector<int> detect(const ResourceState&s, vector<int>* completed=nullptr) {
    Vec work=s.avail;
    vector<bool> finish(s.ids.size());
    vector<int> order;

    for(int i=0;i<(int)s.ids.size();i++)
        finish[i]=(units(s.alloc[i])==0);

    for(int i=0;i<(int)s.ids.size();i++)
        if(finish[i])
            order.push_back(i);

    bool change=true;

    while(change) {
        change=false;

        for(int i=0;i<(int)s.ids.size();i++) {
            if(!finish[i]&&leq(s.request[i],work)) {
                work=add(work,s.alloc[i]);
                finish[i]=true;
                order.push_back(i);
                change=true;
            }
        }
    }

    vector<int>d;

    for(int i=0;i<(int)finish.size();i++)
        if(!finish[i])
            d.push_back(i);

    if(completed)
        *completed=order;

    return d;
}

void deadlockModule() {
    cout<<"\nDEADLOCK AVOIDANCE / DETECTION / RECOVERY\n";

    auto s=readBanker("inputs/banker.txt",false);
    auto seq=safety(s);

    cout<<"Banker safe sequence: ";

    if(seq.empty())
        cout<<"UNSAFE\n";
    else {
        for(int i:seq)
            cout<<s.ids[i]<<" ";

        cout<<"\n";
    }

    ifstream in("inputs/banker.txt");
    int r,n;
    in>>r>>n;

    int tmp;

    for(int i=0;i<3+3;i++)
        in>>tmp;

    for(int i=0;i<n;i++) {
        string token;

        for(int j=0;j<7;j++)
            in>>token;
    }

    int k;
    in>>k;

    for(int z=0;z<k;z++) {
        string id;
        Vec req{};

        in>>id>>req[0]>>req[1]>>req[2];

        auto it=find(s.ids.begin(),s.ids.end(),id);
        string reason;

        if(it==s.ids.end())
            reason="DENIED (unknown process)";
        else {
            int i=(int)(it-s.ids.begin());
            Vec need=sub(s.claim[i],s.alloc[i]);

            if(!leq(req,need))
                reason="DENIED (exceeds need)";
            else if(!leq(req,s.avail))
                reason="DENIED (resources not available)";
            else {
                auto trial=s;
                trial.avail=sub(trial.avail,req);
                trial.alloc[i]=add(trial.alloc[i],req);

                auto safe=safety(trial);

                if(safe.empty())
                    reason="DENIED (leaves system unsafe)";
                else {
                    s=trial;
                    reason="GRANTED";
                }
            }
        }

        cout<<"Request "<<id<<" ";

        for(int x:req)
            cout<<x<<" ";

        cout<<": "<<reason<<"\n";
    }

    auto d=readBanker("inputs/detection.txt",true);
    auto dead=detect(d);

    auto show=[&]() {
        cout<<"Deadlocked: ";

        if(dead.empty())
            cout<<"none";

        for(int i:dead)
            cout<<d.ids[i]<<" ";

        cout<<"\n";
    };

    cout<<"\nInitial detection: ";
    show();

    cout<<"Recovery victim order and state:\n";

    vector<int> victims;

    while(!dead.empty()) {
        int v=dead[0];

        for(int i:dead) {
            if(units(d.alloc[i])<units(d.alloc[v])||
               (units(d.alloc[i])==units(d.alloc[v])&&d.ids[i]<d.ids[v]))
                v=i;
        }

        cout<<"Terminate "<<d.ids[v]<<" (held units="<<units(d.alloc[v])<<")\n";

        victims.push_back(v);
        d.avail=add(d.avail,d.alloc[v]);
        d.alloc[v]={0,0,0};
        d.request[v]={0,0,0};

        vector<int> completed;
        dead=detect(d,&completed);

        cout<<"Available="<<d.avail[0]<<","<<d.avail[1]<<","<<d.avail[2]<<"; ";
        show();

        cout<<"Allocations after recovery: ";

        for(size_t z=0;z<d.ids.size();z++)
            cout<<d.ids[z]<<"=("<<d.alloc[z][0]<<","<<d.alloc[z][1]<<","<<d.alloc[z][2]<<") ";

        cout<<"\n";

        if(dead.empty()) {
            cout<<"Final completion sequence: ";

            for(int idx:completed)
                if(find(victims.begin(),victims.end(),idx)==victims.end())
                    cout<<d.ids[idx]<<" ";

            cout<<"\n";
        }
    }
}

struct Hole {
    int start,size;
};

void memoryModule(const vector<Job>&jobs) {
    cout<<"\nMEMORY MANAGEMENT (dynamic partitions)\n";

    for(string mode:{"Best Fit","Worst Fit","Next Fit"}) {
        vector<Hole> holes={{0,100},{100,500},{600,200},{800,300},{1100,600}};
        vector<pair<string,pair<int,int>>> used;
        int cursor=0;
        vector<string> fail;

        cout<<"\n"<<mode<<"\n";

        for(auto&j:jobs) {
            int b=-1;

            for(int i=0;i<(int)holes.size();i++) {
                if(holes[i].size>=j.memory) {
                    if(mode=="Best Fit"&&(b<0||holes[i].size<holes[b].size))
                        b=i;
                    else if(mode=="Worst Fit"&&(b<0||holes[i].size>holes[b].size))
                        b=i;
                }
            }

            if(mode=="Next Fit") {
                for(int z=0;z<(int)holes.size();z++) {
                    int i=(cursor+z)%max(1,(int)holes.size());

                    if(!holes.empty()&&holes[i].size>=j.memory) {
                        b=i;
                        break;
                    }
                }
            }

            if(b<0) {
                fail.push_back(j.pid);
                cout<<j.pid<<" unallocated (request "<<j.memory<<" KB)\n";
            }
            else {
                int start=holes[b].start;

                used.push_back({j.pid,{start,j.memory}});

                holes[b].start+=j.memory;
                holes[b].size-=j.memory;

                if(holes[b].size==0)
                    holes.erase(holes.begin()+b);

                cursor=holes.empty()?0:b%(int)holes.size();

                cout<<j.pid<<" allocated at "<<start<<"-"<<start+j.memory-1<<" KB\n";
            }

            cout<<"Memory map: ";

            for(auto&u:used)
                cout<<u.first<<"["<<u.second.first<<","<<u.second.first+u.second.second<<") ";

            cout<<"| HOLES ";

            for(auto&h:holes)
                cout<<"["<<h.start<<","<<h.start+h.size<<")="<<h.size<<" ";

            cout<<"\n";
        }

        int total=0,largest=0;

        for(auto&h:holes) {
            total+=h.size;
            largest=max(largest,h.size);
        }

        cout<<"Unallocated: ";

        if(fail.empty())
            cout<<"none";

        for(auto&id:fail)
            cout<<id<<" ";

        cout<<"\nTotal free="<<total<<" KB, largest hole="<<largest<<" KB\n";

        for(auto&id:fail) {
            auto it=find_if(jobs.begin(),jobs.end(),[&](const Job&j) {
                return j.pid==id;
            });

            cout<<id<<" failure: "<<(total>=it->memory?"external fragmentation":"insufficient total free memory")<<"\n";
        }
    }

    cout<<"\nDISK SCHEDULING (head=53, tracks 0-199)\n";

    vector<pair<string,vector<int>>> orders;
    vector<int> fc;

    for(auto&j:jobs)
        fc.push_back(j.track);

    orders.push_back({"FCFS",fc});

    vector<int> hi,lo;

    for(auto&j:jobs)
        (j.track>=53?hi:lo).push_back(j.track);

    sort(hi.begin(),hi.end());
    sort(lo.begin(),lo.end());

    auto revlo=lo;
    reverse(revlo.begin(),revlo.end());

    vector<int> scan=hi;
    scan.push_back(199);
    scan.insert(scan.end(),revlo.begin(),revlo.end());

    orders.push_back({"SCAN",scan});

    vector<int> cscan=hi;
    cscan.push_back(199);
    cscan.push_back(0);
    cscan.insert(cscan.end(),lo.begin(),lo.end());

    orders.push_back({"C-SCAN",cscan});

    vector<int> look=hi;
    look.insert(look.end(),revlo.begin(),revlo.end());

    orders.push_back({"LOOK",look});

    int bestMove=INT_MAX;
    string bestName;

    for(auto&x:orders) {
        int head=53,total=0;

        cout<<x.first<<" order: ";

        for(int idx=0;idx<(int)x.second.size();idx++) {
            int t=x.second[idx];
            int dist=abs(t-head);

            total+=dist;

            if((x.first=="SCAN"||x.first=="C-SCAN")&&idx==(int)hi.size())
                cout<<"[end 199:"<<dist<<"] ";
            else if(x.first=="C-SCAN"&&idx==(int)hi.size()+1)
                cout<<"[return 0:"<<dist<<"] ";
            else
                cout<<t<<"("<<dist<<") ";

            head=t;
        }

        cout<<" total head movement="<<total<<"\n";

        if(total<bestMove) {
            bestMove=total;
            bestName=x.first;
        }
    }

    cout<<"Recommended: "<<bestName<<" (minimum total head movement="<<bestMove<<").\n";
}

int main() {
    try {
        cout<<"NIIT-OS SIMULATOR\n"
            <<"1. Process & CPU scheduling\n"
            <<"2. Multithreading & synchronization\n"
            <<"3. Deadlock management\n"
            <<"4. Memory & disk scheduling\n"
            <<"5. Run all modules\n"
            <<"Choice: "<<flush;

        int choice;

        if(!(cin>>choice)||choice<1||choice>5) {
            cerr<<"Invalid menu choice.\n";
            return 2;
        }

        auto jobs=readJobs();

        if(choice==1||choice==5)
            processModule(jobs);

        if(choice==2||choice==5)
            threadModule(jobs);

        if(choice==3||choice==5)
            deadlockModule();

        if(choice==4||choice==5)
            memoryModule(jobs);

        return 0;
    }
    catch(const exception&e) {
        cerr<<"ERROR: "<<e.what()<<"\n";
        return 1;
    }
}
