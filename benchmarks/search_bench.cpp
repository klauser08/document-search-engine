#include "../SearchEngine.h"
#include "../LRUCache.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <random>
#include <stdexcept>
using namespace std;
using Clock=chrono::steady_clock;
using Result=pair<string,int>;
using Words=unordered_set<string>;
Words tokenize(const string& s){Words w; string t; for(unsigned char c:s){if(isalnum(c)) t+=char(tolower(c)); else if(!t.empty()){w.insert(t);t.clear();}} if(!t.empty())w.insert(t);return w;}
struct Scan{vector<string> docs;vector<Words> words;Result search(const string& s)const{auto q=tokenize(s);int best=0,id=-1;for(size_t i=0;i<docs.size();++i){int score=0;for(auto& t:q)score+=words[i].count(t);if(score>best){best=score;id=i;}}return {id<0?"":docs[id],best};}};
volatile size_t sink=0;
template<class F> double timing(const vector<string>& q,F f){auto t=Clock::now();size_t sum=0;for(auto& s:q)sum+=f(s);auto ns=chrono::duration<double,micro>(Clock::now()-t).count();sink+=sum;return ns/q.size();}
double median(vector<double> x){sort(x.begin(),x.end());return x[x.size()/2];}
int main(){mt19937 rng(42);cout<<"type,docs,workload,queries,capacity,baseline_us,optimized_us,hits\n";for(int n:{1000,5000,10000}){Scan b;SearchEngine e;auto file=filesystem::temp_directory_path()/ ("search-bench-"+to_string(Clock::now().time_since_epoch().count())+".txt");{ofstream out(file);for(int i=0;i<n;i++){string s="common group"+to_string(i%20)+" id"+to_string(i);for(int j=0;j<12;j++)s+=" term"+to_string(rng()%5000);out<<s<<'\n';b.docs.push_back(s);b.words.push_back(tokenize(s));}}if(!e.loadDocuments(file.string())||e.documentCount()!=n)throw runtime_error("load failed");filesystem::remove(file);
for(string workload:{"selective","common"}){vector<string> q;for(int i=0;i<100;i++)q.push_back(workload=="selective"?"id"+to_string(rng()%n)+" term"+to_string(rng()%5000):"common group"+to_string(rng()%20));for(auto& s:q)if(b.search(s)!=e.search(s))throw runtime_error("ranking mismatch");auto scan=[&](auto& s){return b.search(s).first.size();};auto idx=[&](auto& s){return e.search(s).first.size();};vector<double> a,z;for(int r=0;r<3;r++){if(r%2){z.push_back(timing(q,idx));a.push_back(timing(q,scan));}else{a.push_back(timing(q,scan));z.push_back(timing(q,idx));}}cout<<"index,"<<n<<','<<workload<<','<<q.size()<<",0,"<<median(a)<<','<<median(z)<<",0\n";}
if(n==10000)for(string workload:{"uniform","hot90"}){vector<string> q;for(int i=0;i<50000;i++){int id=(workload=="hot90"&&rng()%10<9)?rng()%4:rng()%n;q.push_back("id"+to_string(id)+" term4999");}for(int cap:{5,128}){vector<double>a,z;size_t hits=0;for(int r=0;r<3;r++){LRUCache c(cap);size_t h=0;auto uncached=[&](auto& s){return e.search(s).first.size();};auto cached=[&](auto& s){string v;if(c.get(s,v))h++;else{v=e.search(s).first;c.put(s,v);}return v.size();};if(r%2){z.push_back(timing(q,cached));a.push_back(timing(q,uncached));}else{a.push_back(timing(q,uncached));z.push_back(timing(q,cached));}hits=h;}LRUCache check(cap);for(auto& s:q){string v;if(!check.get(s,v)){v=e.search(s).first;check.put(s,v);}if(v!=e.search(s).first)throw runtime_error("cache mismatch");}cout<<"cache,"<<n<<','<<workload<<','<<q.size()<<','<<cap<<','<<median(a)<<','<<median(z)<<','<<hits<<'\n';}}
}}
