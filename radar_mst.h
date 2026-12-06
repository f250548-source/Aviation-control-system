#ifndef RADAR_MST_H
#define RADAR_MST_H

#include "route_finder.h"
#include "space_graph.h"
#include <iostream>
#include <string>
using namespace std;

// One undirected weighted corridor kept in the finished MST edge list
struct edge {
    int from;
    int to;
    int weight;
};

// Module 9: Minimum spanning tree using Prim's algorithm with a custom min-heap
class radar_mst {
private:
    // Non-owning pointer to the shared airspace graph
    space_graph* graph_ref;

    // Dynamic array of corridors chosen by Prim (owned by this class)
    edge* mst_edges;
    int mst_edge_count;
    int mst_total_cost;
    int mst_capacity;

    // Sentinel "infinite" key used before a sector is reached
    static const int LARGE_KEY = 1000000000;

    // Grow the owned MST edge array so it can hold needed_count edges
    void ensure_mst_capacity(int needed_count);

    // Hand-written BFS over a temporary edge list, skipping ignore_index.
    // Used by verify_connectivity to prove each MST edge is a bridge.
    bool is_connected_with_edges(edge* edge_list, int edge_count, int sector_count,
                                 int ignore_index);

public:
    // Store a non-owning reference to the airspace graph
    radar_mst(space_graph* graph);

    // Free the owned MST edge array
    ~radar_mst();

    // Minimum spanning tree using Prim's algorithm with a custom min-heap
    void compute_mst();

    // Print algorithm name, each selected corridor, and the total cost
    void display_mst();

    // Remove each MST edge in turn, BFS the rest, and show the network disconnects
    void verify_connectivity();

    // Accessors for game_engine / menu
    int get_mst_edge_count();
    int get_mst_total_cost();
};

#endif
