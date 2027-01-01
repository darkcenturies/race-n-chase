"""Use one route solver while keeping each graph's addresses and travel rules."""
from pathlib import Path


_HEADER = '#include "RouteCore.h"'
_BRIDGE = """
    auto dropRoute = [&](CPathNode* n) { RemoveNodeFromList(n); };
    struct RouteState {
        decltype(bucketHead)& first;
        decltype(routeGoal)& goal;
        decltype(routeEdge)& edge;
        decltype(dropRoute)& drop;
        decltype(queueRoute)& queue;
        decltype(stopRoute)& stop;
    } route = {bucketHead, routeGoal, routeEdge, dropRoute, queueRoute, stopRoute};
    static const RncRouteOps routeOps = {
        [](void* s, int i) -> void* { return static_cast<RouteState*>(s)->first(i); },
        [](void* n) -> void* { return static_cast<CPathNode*>(n)->GetNext(); },
        [](void* s, void* n) -> int { return static_cast<RouteState*>(s)->goal(static_cast<CPathNode*>(n)); },
        [](void* n) -> int { return static_cast<CPathNode*>(n)->DEGREE; },
        [](void* n) -> int { return static_cast<CPathNode*>(n)->DISTANCE; },
        [](void* s, void* n, int i, int* cost) -> void* {
            return static_cast<RouteState*>(s)->edge(static_cast<CPathNode*>(n), i, cost);
        },
        [](void* s, void* n) { static_cast<RouteState*>(s)->drop(static_cast<CPathNode*>(n)); },
        [](void* s, void* n, int d, int fresh) -> int {
            return static_cast<RouteState*>(s)->queue(static_cast<CPathNode*>(n), d, fresh);
        },
        [](void* s, int d) -> int { return static_cast<RouteState*>(s)->stop(d); }
    };
"""


def _classic(text, iii):
    func = text.index("CPathFind::DoPathSearch(")
    start = text.index("for(i = 0; numPathsFound", func)
    end = text.index("// Find out whence to start tracing back", start)
    if "int dist = node->distance + m_distances[node->firstLink + j];" not in text[start:end]:
        raise ValueError("Unrecognized path cost")
    goal = ("m_mapObjects[n->objectIndex] == startObj && "
            "(startNodeId < 0 || n == &m_pathNodes[startNodeId])" if iii
            else "n == &m_pathNodes[startNodeId]")
    goals = "numPathsToTry - numPathsFound" if iii else "1 - numPathsFound"
    body = """
    auto bucketHead = [&](int b) { return m_searchNodes[b].GetNext(); };
    auto routeGoal = [&](CPathNode* n) { return GOAL; };
    auto routeEdge = [&](CPathNode* n, int k, int* cost) -> CPathNode* {
        const int link = n->firstLink + k;
        *cost = m_distances[link];
        return &m_pathNodes[ConnectedNode(link)];
    };
    auto queueRoute = [&](CPathNode* n, int d, int fresh) -> int {
        if (fresh) {
            if (numNodesToBeCleared >= (int)ARRAY_SIZE(apNodesToBeCleared)) return 0;
            apNodesToBeCleared[numNodesToBeCleared++] = n;
        }
        AddNodeToList(n, d);
        return 1;
    };
    auto stopRoute = [](int) { return false; };
""".replace("GOAL", goal)
    body += _BRIDGE.replace("DEGREE", "numLinks").replace("DISTANCE", "distance")
    body += """
    if (!RncRouteSearch(&routeOps, &route, ARRAY_SIZE(m_searchNodes), MAX_DIST, GOALS)) {
        for (i = 0; i < numNodesToBeCleared; ++i)
            apNodesToBeCleared[i]->distance = MAX_DIST;
        *pNumNodes = 0;
        if (pDist) *pDist = 100000.0f;
        return;
    }

    """.replace("GOALS", goals)
    return text[:start].rstrip() + "\n" + body + text[end:]


def _sa(text):
    func = text.index("CPathFind::DoPathSearch(")
    start = text.index("    CurrentHashValue = 0;", func)
    # Keep upstream loaded-region, lane, forbidden-node and water checks verbatim.
    policy = text[text.index("                const int iRegionIndex", start):
                  text.index("                        CandidateDist =", start)]
    if not all(name in policy for name in ("bDontGoAgainstTraffic", "NodeToAvoid", "bAmphibiousVehicle")):
        raise ValueError("Unrecognized route restrictions")
    stop = text.index("NodesOnListDuringPathfinding == 0 ||", start)
    limits = text[stop:text.index(")\n        {", stop)]
    failure = text.index("            *pNumNodesGiven = 0;", stop)
    end = text.index("    pNumNodesGiven[0] = 0;", failure)
    cleanup = text[failure:text.index("\n        }", failure)]
    body = """
    auto bucketHead = [&](int b) { return apHashTable[b]; };
    auto routeGoal = [&](CPathNode* n) { return n == pStartNode; };
    auto routeEdge = [&](CPathNode* pCurrNode, int Neighbours, int* cost) -> CPathNode* {
""" + policy + """
                        *cost = pAdjacentNodesDist[iRegionIndex][iNeighbourIndex];
                        return pCandidateNode;
                    }
                }
                return NULL;
    };
    auto queueRoute = [&](CPathNode* n, int d, int fresh) -> int {
        if (fresh) {
            if (NumNodesToBeCleared >= PF_MAXNUMNODES_INSEARCH) return 0;
            aNodesToBeCleared[NumNodesToBeCleared++] = n->Address;
        }
        AddNodeToList(n, d);
        return 1;
    };
    auto stopRoute = [&](int CurrentRoughDist) -> bool { return """ + limits + """; };
"""
    body += _BRIDGE.replace("DEGREE", "NumberAdjNodes").replace("DISTANCE", "DistanceToTarget")
    body += """
    if (!RncRouteSearch(&routeOps, &route, PF_HASH_TABLE_SIZE, PF_DISTANCE_UNREACHED, 1)) {
""" + cleanup + """
    }

"""
    return text[:start] + body + text[end:]


def _curve(text, sa):
    func = text.index("CCurves::CalcCurvePoint(")
    start = text.index("resultSpeed.x =" if sa else "*pOutDir = CVector(", func)
    end = text.index("\n}", start)
    if text[start:end].count("0.001f") != 2:
        raise ValueError("Unrecognized traffic velocity")
    speed = ("""RncRouteVelocity(startDir.x, startDir.y, endDir.x, endDir.y, Time,
                     BendDist + StraightDist1 + StraightDist2, TraverselTimeInMillis * 0.001f,
                     &resultSpeed.x, &resultSpeed.y);
    resultSpeed.z = 0.0f;""" if sa else
             """RncRouteVelocity(dir1.x, dir1.y, dir2.x, dir2.y, curveCoef, 1.0f,
                     timeOnCurve * 0.001f, &pOutDir->x, &pOutDir->y);
    pOutDir->z = 0.0f;""")
    return text[:start] + speed + text[end:]


def patch(key: str, root: Path) -> None:
    if key not in ("iii", "vc", "openlcs", "sa"):
        raise ValueError(key)
    sa = key == "sa"
    folder = root / "src" / ("Game/Control" if sa else "control")
    changes = {}
    for file in ("PathFind.cpp", "Curves.cpp"):
        path = folder / (file.lower() if sa else file)
        text = path.read_bytes().decode("latin1")
        if _HEADER in text:
            continue
        newline = "\r\n" if "\r\n" in text else "\n"
        text = text.replace("\r\n", "\n")
        if file == "Curves.cpp":
            text = _curve(text, sa)
        else:
            text = _sa(text) if sa else _classic(text, key == "iii")
        start = text.index("#include")
        text = text[:start] + _HEADER + "\n" + text[start:]
        changes[path] = text.replace("\n", newline).encode("latin1")
    for path, data in changes.items():
        path.write_bytes(data)
