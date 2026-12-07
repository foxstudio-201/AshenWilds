#include "world/VoxelWorld.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace wilds {
namespace {
bool timber(Block b){return IsTrunk(b)||TreePart(b)||IsCanopy(b);}
int chunk(int x){return int(std::floor(x/double(Chunk)));}
int distance2(Cell a,Cell b){
    int x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    return x*x+y*y+z*z;
}
}
std::array<float,3> FallingTree::Center(Cell p)const{
    float x=float(p.x-pivot.x),z=float(p.z-pivot.z),y=p.y-pivot.y-.5f;
    float along=x*dx+z*dz,c=std::cos(angle),s=std::sin(angle);
    float offset=slide+along*(c-1)+y*s;
    return {pivot.x+.5f+x+offset*dx,pivot.y+1.f+lift+y*c-along*s,pivot.z+.5f+z+offset*dz};
}
float FallingTree::Interval()const{return std::clamp(4.f/std::max(size_t(1),cells.size()),.021f,.13f);}
float FallingTree::Scale(size_t i)const{
    if(!landed||i!=first||release<=0)return 1.f;
    float t=std::min(1.f,release/Interval());return 1-t*t*(3-2*t);
}
bool VoxelWorld::FellTree(Cell cut,float dx,float dz,bool dropsOnly){
    Block material=Get(cut.x,cut.y,cut.z);
    if(!IsTrunk(material))return false;
    const auto cutKey=Key(cut.x,cut.y,cut.z);
    if(stumpCells_.contains(cutKey))return false;
    auto owner=treeOwners_.find(cutKey);
    bool natural=owner!=treeOwners_.end()&&!edits_.contains(cutKey);
    const auto ownerKey=natural?owner->second:cutKey;
    Cell origin=natural?Decode(ownerKey):cut;
    std::vector<TreeCell> nodes;
    std::unordered_map<KeyType,int> index;
    auto add=[&](Cell p,Block block){
        if(index.emplace(Key(p.x,p.y,p.z),int(nodes.size())).second)nodes.push_back({p,block});
    };
    if(natural){
        for(int z=chunk(origin.z-TreeReach);z<=chunk(origin.z+TreeReach);++z)for(int x=chunk(origin.x-TreeReach);x<=chunk(origin.x+TreeReach);++x){
            for(auto k:Extras({x,z})){
                auto it=treeOwners_.find(k);
                if(it!=treeOwners_.end()&&it->second==ownerKey&&!edits_.contains(k))add(Decode(k),trees_.at(k));
            }
        }
    }else{
        add(cut,material);
        for(size_t i=0;i<nodes.size();++i){
            Cell p=nodes[i].cell;
            if(nodes.size()>1024||distance2(p,cut)>32*32)return false;
            for(int y=-1;y<=1;++y)for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x){
                Cell q{p.x+x,p.y+y,p.z+z};auto k=Key(q.x,q.y,q.z);
                auto it=edits_.find(k);
                if(it!=edits_.end()&&timber(it->second))add(q,it->second);
            }
        }
    }
    if(!index.contains(cutKey)||std::none_of(nodes.begin(),nodes.end(),[](auto n){return IsCanopy(n.type);}))return false;
    int base=TopY()+1;
    for(auto n:nodes)if(IsTrunk(n.type))base=std::min(base,n.cell.y);
    const int count=int(nodes.size()),cutIndex=index.at(cutKey);
    std::vector<int> cost(count,std::numeric_limits<int>::max()),parent(count,-1),order;
    using Visit=std::pair<int,int>;
    std::priority_queue<Visit,std::vector<Visit>,std::greater<Visit>> queue;
    for(int i=0;i<count;++i)if(IsTrunk(nodes[i].type)&&nodes[i].cell.y==base){cost[i]=0;queue.push({0,i});}
    while(!queue.empty()){
        auto [dist,i]=queue.top();queue.pop();
        if(cost[i]!=dist)continue;
        order.push_back(i);
        auto [p,block]=nodes[i];
        for(int y=-1;y<=1;++y)for(int z=-1;z<=1;++z)for(int x=-1;x<=1;++x){
            auto it=index.find(Key(p.x+x,p.y+y,p.z+z));
            if(it==index.end())continue;
            int j=it->second;Block next=nodes[j].type;
            if((IsCanopy(block)&&!IsCanopy(next))||(!IsTrunk(block)&&IsTrunk(next)))continue;
            int step=10*(x*x+y*y+z*z)+(IsCanopy(next)?45:0);
            if(dist+step<cost[j]){cost[j]=dist+step;parent[j]=i;queue.push({cost[j],j});}
        }
    }
    std::vector<bool> falls(count);
    FallingTree tree;tree.pivot=cut;
    float length=std::hypot(dx,dz);
    if(!std::isfinite(length)||length<.001f){dx=0;dz=1;length=1;}
    tree.dx=dx/length;tree.dz=dz/length;
    for(int i:order){
        falls[i]=i==cutIndex||(natural&&IsTrunk(nodes[i].type)&&nodes[i].cell.y>cut.y)||
            (parent[i]>=0&&falls[parent[i]]);
    }
    int wood=0,top=cut.y;
    for(int i=0;i<count;++i){
        auto n=nodes[i];
        if(i==cutIndex||(IsTrunk(n.type)&&n.cell.y<=cut.y))continue;
        if(!falls[i]&&!(natural&&n.cell.y>cut.y))continue;
        tree.cells.push_back(n);top=std::max(top,n.cell.y);wood+=!IsCanopy(n.type);
    }
    // A bare tip above a lower crown is itself the whole detached section.
    if(tree.cells.empty()){tree.cells.push_back(nodes[cutIndex]);++wood;}
    if(!Set(cut,Block::Air))return false;
    // A low branch can remain on a tall stump after its crown has fallen.
    // For constructed trees only mark the trunk leading back to this cut.
    if(natural){
        for(auto [p,type]:nodes)
            if(IsTrunk(type)&&p.y<=cut.y&&p!=cut)stumpCells_.insert(Key(p.x,p.y,p.z));
    }else{
        for(int i=parent[cutIndex];i>=0;i=parent[i]){
            auto p=nodes[i].cell;
            stumpCells_.insert(Key(p.x,p.y,p.z));
        }
    }
    tree.dropsOnly=dropsOnly;
    if(dropsOnly){tree.landed=true;tree.spin=0;}
    for(auto n:tree.cells){
        if(n.cell!=cut)Set(n.cell,Block::Air);
        auto pos=ChunkPos{chunk(n.cell.x),chunk(n.cell.z)};
        int slot=(pos.first%Grid+Grid)%Grid+Grid*((pos.second%Grid+Grid)%Grid);
        if(resident_[slot]==pos)felledChunks.insert(slot);
    }
    tree.heavy=wood>=22||top-cut.y>=10;
    tree.lever=float(std::max(1,top-cut.y));
    std::stable_sort(tree.cells.begin(),tree.cells.end(),[&](auto a,auto b){
        auto key=[&](TreeCell n){
            int layer=IsTrunk(n.type)||IsRoot(n.type)?0:IsCanopy(n.type)?2:1;
            return std::tuple{layer,cost[index.at(Key(n.cell.x,n.cell.y,n.cell.z))],distance2(n.cell,cut),n.cell.x,n.cell.z,n.cell.y};
        };
        return key(a)<key(b);
    });
    fallingTrees.push_back(std::move(tree));return true;
}

void VoxelWorld::StepFallingTrees(float dt){
    if(fallingTrees.empty()||!(dt>0))return;
    int ticks=std::max(1,int(std::ceil(std::min(dt,.2f)*120.f)));
    float step=std::min(dt,.2f)/ticks;
    for(auto& tree:fallingTrees){
        float axialMoment=0,sideMoment=0,inertia=0;
        if(!tree.landed){
            for(const auto& [cell,type]:tree.cells){
                const float mass=IsTrunk(type)?1.f:IsCanopy(type)?.12f:.38f;
                const float height=cell.y-tree.pivot.y-.5f;
                const float along=(cell.x-tree.pivot.x)*tree.dx+(cell.z-tree.pivot.z)*tree.dz;
                axialMoment+=mass*height;
                sideMoment+=mass*along;
                inertia+=mass*(height*height+along*along+1.f/6.f);
            }
        }
        for(int tick=0;tick<ticks&&tree.first<tree.cells.size();++tick){
            if(tree.landed){
                tree.release+=step;
                while(tree.release>=tree.Interval()&&tree.first<tree.cells.size()){
                    tree.release-=tree.Interval();
                    auto piece=tree.cells[tree.first++];auto at=tree.Center(piece.cell);
                    int x=int(std::floor(at[0])),z=int(std::floor(at[2]));
                    for(int y=int(std::floor(at[1]));y<=TopY();++y){
                        Block surface=Get(x,y,z);
                        if(!IsSolid(surface)||timber(surface))break;
                        at[1]=std::max(at[1],y+BlockSurface(surface,at[0]-x,at[2]-z)+.02f);
                    }
                    const float forward=tree.slideSpeed+tree.spin*(at[1]-(tree.pivot.y+1.f+tree.lift));
                    drops.push_back({piece.type,at[0],at[1],at[2],tree.dx*forward,.6f+tree.verticalSpeed,tree.dz*forward,0});
                }
                if(tree.first==tree.cells.size())break;
            }
            if(tree.dropsOnly)continue;
            // The cut end stays on the fall line. Once the crown lands, the
            // remaining pieces can settle vertically as their supports disappear.
            constexpr float maxTilt=1.90f;
            if(!tree.landed){
                const float torque=axialMoment*std::sin(tree.angle)+sideMoment*std::cos(tree.angle);
                const float acceleration=std::max(4.f/tree.lever,15.f*torque/std::max(.01f,inertia));
                tree.spin=std::min(2.6f,tree.spin+step*acceleration);
                tree.angle=std::min(maxTilt,tree.angle+step*tree.spin);
            }
            tree.verticalSpeed=std::max(-24.f,std::min(0.f,tree.verticalSpeed)-step*15.f);
            tree.lift+=step*tree.verticalSpeed;
            float penetration=0;
            bool crownContact=false;
            const float s=std::sin(tree.angle),c=std::cos(tree.angle);
            const float verticalExtent=.5f*(std::abs(c)+s*(std::abs(tree.dx)+std::abs(tree.dz)));
            for(size_t i=tree.first;i<tree.cells.size();++i){
                const auto piece=tree.cells[i];
                auto pos=tree.Center(piece.cell);
                bool leaf=IsCanopy(piece.type);
                float radius=leaf?.36f:TreePart(piece.type)?.34f:.48f;
                if(!tree.hit&&recipe.mode!=Mode::Creative&&player.health>0&&tree.angle>.07f&&
                   std::abs(pos[0]-player.x)<radius+.3f&&std::abs(pos[2]-player.z)<radius+.3f&&
                   pos[1]+radius>player.y&&pos[1]-radius<player.y+player.Height()){
                    if(tree.heavy&&player.health>0){player.health=0;player.deathCause=Traveler::Cause::Tree;}
                    else player.Hit(std::clamp(int(tree.lever*3+tree.spin*4),5,45),Traveler::Cause::Tree);
                    tree.hit=true;
                }
                const float bottom=pos[1]-(leaf||TreePart(piece.type)?radius:verticalExtent);
                float along=(pos[0]-tree.pivot.x-.5f)*tree.dx+(pos[2]-tree.pivot.z-.5f)*tree.dz;
                if(bottom<=FloorY()){penetration=std::max(penetration,FloorY()-bottom);crownContact|=along>tree.lever*.3f;continue;}
                int y=int(std::floor(bottom));
                for(float ox:{-.28f,.28f})for(float oz:{-.28f,.28f}){
                    float px=pos[0]+ox,pz=pos[2]+oz;
                    int x=int(std::floor(px)),z=int(std::floor(pz));
                    Block ground=Get(x,y,z);
                    const bool stump=x==tree.pivot.x&&z==tree.pivot.z&&y<tree.pivot.y;
                    if(!IsSolid(ground)||(timber(ground)&&!stump))continue;
                    float depth=y+BlockSurface(ground,px-x,pz-z)-bottom;
                    penetration=std::max(penetration,depth);
                    if(depth>0&&along>tree.lever*.3f)crownContact=true;
                }
            }
            if(penetration>0){
                tree.lift+=penetration;
                tree.verticalSpeed=0;
                if(!tree.landed&&(crownContact||tree.angle>=maxTilt)){
                    tree.landed=true;
                    tree.release=-.22f;
                }
                if(tree.landed){tree.spin=0;tree.slideSpeed=0;}
            }
        }
    }
    std::erase_if(fallingTrees,[](const auto& t){return t.first==t.cells.size();});
}
}
