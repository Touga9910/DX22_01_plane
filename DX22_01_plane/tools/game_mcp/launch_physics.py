"""Bounded launch-world prediction following native CCD contact episodes.

Ports the order/overlap/slop contracts of ContinuousBallStepper and
BallPhysicsRules; does not reproduce spawned actors or all gameplay abilities.
No artificial post-contact nudges. Completion is not a safety guarantee.
"""
import math
from ctypes import c_float

def f(x): return c_float(x).value
def add(a,b): return (f(a[0]+b[0]),f(a[1]+b[1]))
def sub(a,b): return (f(a[0]-b[0]),f(a[1]-b[1]))
def mul(a,k): return (f(a[0]*k),f(a[1]*k))
def dot(a,b): return a[0]*b[0]+a[1]*b[1]
def fdot(a,b): return f(f(a[0]*b[0])+f(a[1]*b[1]))
def norm(a): return f(math.sqrt(max(0,fdot(a,a))))
def unit(a):
    size=max(1e-12,norm(a))
    return (f(a[0]/size),f(a[1]/size))
def xy(p): return (f(p.get('x',0)),f(p.get('z',0)))

def sphere_time(p,v,r,limit,trigger=False):
    d,s,a=dot(p,p),dot(v,v),dot(p,v)
    if d<=(r+.0001)**2:
        return 0. if trigger or d<max(0,r-.0001)**2 or a<-.00001*r else math.inf
    if s<=1e-20 or a>=0: return math.inf
    disc=a*a-s*(d-r*r)
    if disc<0:return math.inf
    t=(d-r*r)/(-a+math.sqrt(disc))
    return t if 0<=t<=limit else math.inf

def closest(p,a,b):
    edge=sub(b,a);den=dot(edge,edge)
    t=f(dot(sub(p,a),edge)/den) if den>1e-20 else 0.
    return add(a,mul(edge,max(0.,min(1.,t)))),t

def _prepare_wall(wall,interior=None):
    a,b=wall;edge=sub(b,a);den=dot(edge,edge);size=math.sqrt(den)
    tangent=mul(edge,f(1/f(size))) if size>1e-12 else None
    inward=None
    if interior is not None:
        # Environment correction uses Normalize's division, while TOI uses a
        # float reciprocal. Keep both original rounding paths distinct.
        direction=unit(edge);inward=(-direction[1],direction[0])
        if fdot(sub(interior,a),inward)<0:inward=mul(inward,-1.)
    return a,b,edge,den,size,tangent,(min(a[0],b[0]),max(a[0],b[0]),min(a[1],b[1]),max(a[1],b[1])),inward


def _closest_prepared(p,a,edge,den):
    t=f(dot(sub(p,a),edge)/den) if den>1e-20 else 0.
    return add(a,mul(edge,max(0.,min(1.,t)))),t


def _wall_time_prepared(p,v,r,wall,limit,end):
    a,b,edge,den,size,tangent,(min_x,max_x,min_z,max_z),_=wall
    if (max(p[0],end[0])+r+.0001<min_x or min(p[0],end[0])-r-.0001>max_x or
        max(p[1],end[1])+r+.0001<min_z or min(p[1],end[1])-r-.0001>max_z):return math.inf
    near,_=_closest_prepared(p,a,edge,den);off=sub(p,near);d=math.sqrt(dot(off,off))
    if d<r-.0001 or d<=r+.0001 and dot(off,v)<-.00001*r:return 0.
    earliest=min(sphere_time(sub(p,a),v,r,limit),sphere_time(sub(p,b),v,r,limit))
    if size<=1e-12:return earliest
    n=(-tangent[1],tangent[0]);start=sub(p,a)
    distance,speed=dot(start,n),dot(v,n)
    if abs(speed)>1e-12:
        for side in (-1.,1.):
            if speed*side>=-.00001:continue
            t=(side*r-distance)/speed
            if 0<=t<=limit and 0<=dot(start,tangent)+dot(v,tangent)*t<=size:earliest=min(earliest,t)
    return earliest


def wall_time(p,v,r,wall,limit):
    end=(p[0]+v[0]*limit,p[1]+v[1]*limit)
    return _wall_time_prepared(p,v,r,_prepare_wall(wall),limit,end)

def project_launch(state,stats,position,velocity,*,on_contact=None,max_contacts=64,max_iterations=2048,pierce_remaining=0):
    def body(key,p,v,st,dead=False,hp=0,kind=''):
        return dict(id=key,p=p,v=v,radius=f(st.get('radius',2.4)),mass=f(st.get('mass',1)),
            friction=f(st.get('friction',.02)),restitution=f(st.get('restitution',.8)),
            attack=0 if dead else st.get('attack',1),dead=dead,active=True,hp=hp,kind=kind)
    cue=body('player',tuple(map(f,position)),tuple(map(f,velocity)),stats)
    bodies=[cue]+[body(e['target_id'],xy(e['position']),xy(e.get('velocity',{})),e,e.get('defeated',False),e.get('hp',0),e.get('enemy_id',''))
        for e in state.get('enemies',[]) if not e.get('pocketed') and e.get('position')]
    # Bodies and radii are fixed for this world. Slots survive canonical sorting
    # and avoid sharing cached values across worlds or reused external IDs.
    pair_geometry=[[None]*len(bodies) for _ in bodies]
    for i,a in enumerate(bodies):
        a['pair_slot']=i
        for j,b in enumerate(bodies[i+1:],i+1):
            sep=f(a['radius']+b['radius'])
            pair_geometry[i][j]=pair_geometry[j][i]=(
                frozenset((a['id'],b['id'])),sep,f(sep+.001),f(sep+.0001))
    walls=[(xy(w['start']),xy(w['end'])) for w in state.get('table',{}).get('walls',[])]
    pockets=[(xy(p['position']),f(p.get('radius',3))) for p in state.get('table',{}).get('pockets',[])]
    interior=mul(tuple(map(f,map(sum,zip(*(p for w in walls for p in w))))),f(1/(2*len(walls)))) if walls else (0.,0.)
    prepared_walls=[_prepare_wall(w,interior) for w in walls]
    touching,pierced=set(),set();contacts=[];pocketed=set();wall_events=[]
    distances={b['id']:0. for b in bodies};living_distances=dict(distances);wall_counts={b['id']:0 for b in bodies};post_wall={b['id']:0 for b in bodies}
    elapsed=0.;iterations=0;stop_count=0;cue_simulating=True;quiet_ticks=0;clearance=math.inf;pocket_time=None;complete=False
    def retire(b):
        nonlocal pocket_time
        pocketed.add(b['id']);b['active']=False;b['dead']=True;b['attack']=0;b['v']=(0.,0.)
        if b is cue:pocket_time=elapsed
    def environment(b,start):
        if not b['active']:return
        for center,r in pockets:
            if (center[0]<min(start[0],b['p'][0])-b['radius']-r-.0001 or center[0]>max(start[0],b['p'][0])+b['radius']+r+.0001 or
                center[1]<min(start[1],b['p'][1])-b['radius']-r-.0001 or center[1]>max(start[1],b['p'][1])+b['radius']+r+.0001):continue
            delta=sub(b['p'],start);den=dot(delta,delta)
            t=max(0.,min(1.,dot(sub(center,start),delta)/max(1e-20,den)))
            if dot(sub(center,add(start,mul(delta,t))),sub(center,add(start,mul(delta,t))))<=(b['radius']+r+.0001)**2:
                retire(b);return
        for a,z,edge,den,_,_,(min_x,max_x,min_z,max_z),inward in prepared_walls:
            if (b['p'][0]+b['radius']+.0001<min_x or b['p'][0]-b['radius']-.0001>max_x or
                b['p'][1]+b['radius']+.0001<min_z or b['p'][1]-b['radius']-.0001>max_z):continue
            near,t=_closest_prepared(b['p'],a,edge,den);off=sub(b['p'],near);d=norm(off)
            if d>b['radius']+.0001:continue
            n=inward if 0<t<1 else unit(off) if d>1e-6 else inward
            if d<b['radius'] or fdot(n,off)<0:b['p']=add(near,mul(n,b['radius']))
            speed=fdot(b['v'],n)
            if speed<-.00001:
                b['v']=mul(sub(b['v'],mul(n,f(2*speed))),b['restitution']);wall_counts[b['id']]+=1
                if b is cue:wall_events.append(dict(time=elapsed,position=list(b['p']),velocity=list(b['v'])))
    def resolve():
        nonlocal pierce_remaining
        for b in bodies:environment(b,b['p'])
        for i,a in enumerate(bodies):
            pairs=pair_geometry[a['pair_slot']]
            for b in bodies[i+1:]:
                if not a['active']:break
                if not b['active']:continue
                key,sep,release_distance,contact_distance=pairs[b['pair_slot']]
                offset=sub(b['p'],a['p']);d=norm(offset)
                if d>release_distance:touching.discard(key);pierced.discard(key)
                if d>contact_distance or key in pierced:continue
                # SimpleMath operator/= scales by a float reciprocal; Normalize divides.
                n=mul(offset,f(1/d)) if d>.0001 else unit(sub(a['v'],b['v'])) if norm(sub(a['v'],b['v']))>.01 else (1.,0.)
                player=a is cue or b is cue;other=b if a is cue else a
                pierce=player and not other['dead'] and stats.get('pierce') and pierce_remaining>0
                starts=a['p'],b['p'];ua,ub=fdot(a['v'],n),fdot(b['v'],n)
                if not pierce:
                    overlap=max(0.,f(sep-d))
                    correction=mul(mul(n,overlap),.5)
                    a['p']=sub(a['p'],correction);b['p']=add(b['p'],correction)
                if ua-ub<=.00001:continue
                new=key not in touching;touching.add(key)
                if pierce:
                    pierce_remaining-=1;pierced.add(key)
                    if stats.get('refractAfterPierce'):cue['v']=mul(unit(sub(other['p'],cue['p'])),norm(cue['v']))
                    cue['v']=mul(cue['v'],f(stats.get('pierceSpeedRetention',.75)))
                else:
                    restitution=cue['restitution'] if player else min(a['restitution'],b['restitution']);rel=f(ua-ub);total=f(a['mass']+b['mass'])
                    ta=f(stats.get('knockbackTransfer',1)) if a is cue and not b['dead'] else 1.
                    tb=f(stats.get('knockbackTransfer',1)) if b is cue and not a['dead'] else 1.
                    av=f(ua-f(f(f(f(2*b['mass'])/total)*rel)*restitution)*tb)
                    bv=f(ub+f(f(f(f(2*a['mass'])/total)*rel)*restitution)*ta)
                    a['v']=add(a['v'],mul(n,f(av-ua)));b['v']=add(b['v'],mul(n,f(bv-ub)))
                    if not new:
                        closing=fdot(sub(a['v'],b['v']),n)
                        if closing>0:
                            a['v']=sub(a['v'],mul(n,f(closing*b['mass']/total)));b['v']=add(b['v'],mul(n,f(closing*a['mass']/total)))
                    if player and stats.get('anchor'):cue['v']=(0.,0.)
                if new:
                    event=dict(first=a['id'],second=b['id'],first_position=list(a['p']),second_position=list(b['p']),pierced=bool(pierce),
                        player_contact=player,player_wall_hits=wall_counts['player'],time=elapsed,first_dead=a['dead'],second_dead=b['dead'],
                        first_attack=a['attack'],second_attack=b['attack'],living_enemy_pair=not player and not a['dead'] and not b['dead'])
                    contacts.append(event)
                    for k in (a['id'],b['id']):post_wall[k]+=bool(wall_counts[k])
                    for k in (on_contact(event) or []) if on_contact else []:
                        for body_ in bodies:
                            if body_['id']==k:body_['dead']=True;body_['attack']=0
                    for body_ in bodies:
                        if body_['id'] in event.get('hp_after',{}):body_['hp']=event['hp_after'][body_['id']]
                environment(a,starts[0]);environment(b,starts[1])
    for tick in range(512):
        if tick:
            quiet_ticks=quiet_ticks+1 if all(not b['active'] or fdot(b['v'],b['v'])<.03 for b in bodies) else 0
            if quiet_ticks>10:complete=True;break
        # Native world rebuilds its canonical spatial order each fixed tick.
        bodies.sort(key=lambda b:(b is not cue,b['p'][0],b['p'][1],b['v'][0],b['v'][1],b['radius'],b['mass'],b['restitution'],b['friction'],b['hp'],b['attack'],b['kind']))
        for b in bodies:
            if not b['active']:continue
            speed=norm(b['v'])
            if b is cue:
                # MCP uses FireAutomatedShot: skipSimulationOnNextFixedUpdate=false.
                # The logged launch velocity precedes this first friction update.
                if any('player' in pair and norm(sub(cue['p'],next(x['p'] for x in bodies if x['id'] in pair and x is not cue)))<=cue['radius']+next(x['radius'] for x in bodies if x['id'] in pair and x is not cue)+.001 for pair in pierced):
                    b['v']=mul(unit(b['v']),max(.2,f(speed-b['friction'])));stop_count=0;cue_simulating=True
                elif not cue_simulating:
                    continue  # Native Idle cue is moved by late contacts without re-entering friction simulation.
                elif fdot(b['v'],b['v'])<float(stats.get('anchorStopSpeedSquared',.03) if stats.get('anchor') else .03):
                    stop_count+=1
                    if stop_count>10:b['v']=(0.,0.);cue_simulating=False
                else:
                    stop_count=0;decel=f(min(f(b['friction']*stats.get('anchorBrakeMultiplier',1) if stats.get('anchor') else b['friction']),speed))
                    b['v']=add(b['v'],mul(unit(b['v']),-decel))
            elif fdot(b['v'],b['v'])>.001:
                b['v']=add(b['v'],mul(unit(b['v']),-b['friction'])) if fdot(b['v'],b['v'])>=.03 else (0.,0.)
        resolve();remaining=1.
        while remaining>1e-9 and iterations<max_iterations and len(contacts)<max_contacts:
            earliest=remaining
            for i,a in enumerate(bodies):
                if not a['active']:continue
                for center,r in pockets:earliest=min(earliest,sphere_time(sub(a['p'],center),a['v'],a['radius']+r,remaining,True))
                end=(a['p'][0]+a['v'][0]*remaining,a['p'][1]+a['v'][1]*remaining)
                for w in prepared_walls:earliest=min(earliest,_wall_time_prepared(a['p'],a['v'],a['radius'],w,remaining,end))
                for b in bodies[i+1:]:
                    if b['active'] and frozenset((a['id'],b['id'])) not in pierced:
                        earliest=min(earliest,sphere_time(sub(a['p'],b['p']),sub(a['v'],b['v']),a['radius']+b['radius'],remaining))
            starts={b['id']:b['p'] for b in bodies}
            for b in bodies:
                if not b['active']:continue
                start=b['p'];b['p']=add(start,mul(b['v'],f(earliest)));distances[b['id']]+=norm(sub(b['p'],start))
                if b is not cue and not b['dead']:living_distances[b['id']]+=norm(sub(b['p'],start))
                if b is cue:
                    for center,r in pockets:
                        delta=sub(b['p'],start);t=max(0.,min(1.,dot(sub(center,start),delta)/max(1e-20,dot(delta,delta))))
                        clearance=min(clearance,norm(sub(center,add(start,mul(delta,t))))-b['radius']-r)
            elapsed+=earliest;remaining-=earliest;iterations+=1
            for b in bodies:environment(b,starts[b['id']])
            resolve()
        if iterations>=max_iterations or len(contacts)>=max_contacts:break
        if not cue['active'] and all(not b['active'] or norm(b['v'])<1e-9 for b in bodies):complete=True;break
    return dict(contacts=contacts,pocketed=sorted(pocketed),complete=complete,from_launch=True,friction_mode='fixed_tick',
        solver='native_contact_episode_float32',iterations=iterations,elapsed=elapsed,player_wall_hits=wall_counts['player'],
        distances=distances,living_enemy_distances=living_distances,wall_hits_by_body=wall_counts,post_wall_contacts_by_body=post_wall,
        minimum_player_pocket_clearance=clearance if math.isfinite(clearance) else None,player_pocket_time=pocket_time,
        velocities={b['id']:b['v'] for b in bodies},positions={b['id']:b['p'] for b in bodies},player_wall_events=wall_events,estimate_only=True)
