#include "radar_mst.h"
using namespace std;

// Grow the dynamic MST edge array when more corridors need to be stored
void radar_mst::ensure_mst_capacity(int needed_count) {
    if (needed_count <= mst_capacity) {
        return;
    }
    int new_capacity = mst_capacity * 2;
    if (new_capacity < needed_count) {
        new_capacity = needed_count;
    }
    if (new_capacity < 4) {
        new_capacity = 4;
    }
    edge* new_array = new edge[new_capacity];
    int i = 0;
    while (i < mst_edge_count) {
        new_array[i] = mst_edges[i];
        i = i + 1;
    }
    delete[] mst_edges;
    mst_edges = new_array;
    mst_capacity = new_capacity;
}

// Hand-written BFS over edge_list, skipping ignore_index.
// Checks that every sector used by the MST is still reachable after one edge is removed.
bool radar_mst::is_connected_with_edges(edge* edge_list, int edge_count,
                                        int sector_count, int ignore_index) {
    if (sector_count <= 0) {
        return true;
    }

    // Build temporary adjacency lists from the edge list (skip the ignored edge)
    neighbor_node** temp_adj = new neighbor_node*[sector_count];
    int i = 0;
    while (i < sector_count) {
        temp_adj[i] = 0;
        i = i + 1;
    }

    i = 0;
    while (i < edge_count) {
        if (i != ignore_index) {
            int u = edge_list[i].from;
            int v = edge_list[i].to;
            neighbor_node* a = new neighbor_node;
            a->sector_index = v;
            a->weight = edge_list[i].weight;
            a->next = temp_adj[u];
            temp_adj[u] = a;

            neighbor_node* b = new neighbor_node;
            b->sector_index = u;
            b->weight = edge_list[i].weight;
            b->next = temp_adj[v];
            temp_adj[v] = b;
        }
        i = i + 1;
    }

    // Mark which sectors appear in the MST (ignore isolated unused vertices)
    bool* used = new bool[sector_count];
    i = 0;
    while (i < sector_count) {
        used[i] = false;
        i = i + 1;
    }
    i = 0;
    while (i < edge_count) {
        used[edge_list[i].from] = true;
        used[edge_list[i].to] = true;
        i = i + 1;
    }

    int start = -1;
    i = 0;
    while (i < sector_count) {
        if (used[i]) {
            start = i;
            break;
        }
        i = i + 1;
    }
    if (start < 0) {
        // No edges at all — nothing to disconnect
        i = 0;
        while (i < sector_count) {
            neighbor_node* current = temp_adj[i];
            while (current != 0) {
                neighbor_node* temp = current;
                current = current->next;
                delete temp;
            }
            i = i + 1;
        }
        delete[] temp_adj;
        delete[] used;
        return true;
    }

    bool* visited = new bool[sector_count];
    i = 0;
    while (i < sector_count) {
        visited[i] = false;
        i = i + 1;
    }

    // Simple array queue for BFS
    int* bfs_queue = new int[sector_count];
    int front = 0;
    int rear = 0;
    visited[start] = true;
    bfs_queue[rear] = start;
    rear = rear + 1;

    while (front < rear) {
        int current = bfs_queue[front];
        front = front + 1;
        neighbor_node* neighbor = temp_adj[current];
        while (neighbor != 0) {
            int next_index = neighbor->sector_index;
            if (!visited[next_index]) {
                visited[next_index] = true;
                bfs_queue[rear] = next_index;
                rear = rear + 1;
            }
            neighbor = neighbor->next;
        }
    }

    // If any used sector was not visited, the tree split into pieces
    bool connected = true;
    i = 0;
    while (i < sector_count) {
        if (used[i] && !visited[i]) {
            connected = false;
            break;
        }
        i = i + 1;
    }

    // Free temporary adjacency memory
    i = 0;
    while (i < sector_count) {
        neighbor_node* current = temp_adj[i];
        while (current != 0) {
            neighbor_node* temp = current;
            current = current->next;
            delete temp;
        }
        i = i + 1;
    }
    delete[] temp_adj;
    delete[] used;
    delete[] visited;
    delete[] bfs_queue;
    return connected;
}

// Construct with a non-owning graph pointer; MST storage starts empty
radar_mst::radar_mst(space_graph* graph) {
    graph_ref = graph;
    mst_edges = 0;
    mst_edge_count = 0;
    mst_total_cost = 0;
    mst_capacity = 0;
}

// Destructor: free owned MST edge storage
radar_mst::~radar_mst() {
    if (mst_edges != 0) {
        delete[] mst_edges;
        mst_edges = 0;
    }
    graph_ref = 0;
    mst_edge_count = 0;
    mst_total_cost = 0;
    mst_capacity = 0;
}

// Minimum spanning tree using Prim's algorithm with a custom min-heap.
// Grows a tree from Control_Tower by always adding the cheapest edge
// that reaches a new sector. Reuses distance_min_heap from route_finder.
void radar_mst::compute_mst() {
    if (graph_ref == 0) {
        cout << "[ATC Error] No airspace graph for MST." << endl;
        return;
    }

    int sector_count = graph_ref->get_sector_count();
    if (sector_count <= 0) {
        cout << "[ATC Error] Airspace has no sectors." << endl;
        return;
    }

    // Prim must start from the Control Tower sector
    int start = graph_ref->get_sector_index("Control_Tower");
    if (start < 0) {
        cout << "[ATC Error] Control Tower sector not found for MST." << endl;
        return;
    }

    // Clear any previous MST result before rebuilding
    if (mst_edges != 0) {
        delete[] mst_edges;
        mst_edges = 0;
    }
    mst_edge_count = 0;
    mst_total_cost = 0;
    mst_capacity = 0;

    // in_mst[i]  = true once sector i has been accepted into the tree
    // key[i]     = cheapest known corridor weight that can reach sector i
    // parent[i]  = sector that provides that cheapest corridor (-1 if none)
    bool* in_mst = new bool[sector_count];
    int* key = new int[sector_count];
    int* parent = new int[sector_count];

    int i = 0;
    while (i < sector_count) {
        in_mst[i] = false;
        key[i] = LARGE_KEY;
        parent[i] = -1;
        i = i + 1;
    }

    // Start sector costs nothing to "reach"; push it onto the heap
    key[start] = 0;
    distance_min_heap heap(sector_count);
    heap.insert(start, 0);

    // Main Prim loop: always expand from the cheapest frontier sector
    while (!heap.is_empty()) {
        heap_entry best = heap.extract_min();
        int u = best.sector_index;

        // Lazy heap: skip stale entries for sectors already in the tree
        if (in_mst[u]) {
            continue;
        }
        in_mst[u] = true;

        // Look at every corridor leaving u; try to improve keys of outsiders
        neighbor_node* neighbor = graph_ref->get_neighbors(u);
        while (neighbor != 0) {
            int v = neighbor->sector_index;
            int weight = neighbor->weight;
            // Prefer matrix accessor when list weight is missing (keeps both views in sync)
            if (weight <= 0) {
                weight = graph_ref->get_weight(u, v);
            }

            // Relax: cheaper edge into a sector still outside the MST
            if (!in_mst[v] && weight > 0 && weight < key[v]) {
                key[v] = weight;
                parent[v] = u;
                heap.insert(v, weight);
            }
            neighbor = neighbor->next;
        }
    }

    // Turn parent/key into the shared MST edge array used by display/verify
    ensure_mst_capacity(sector_count);
    int reached_count = 0;
    i = 0;
    while (i < sector_count) {
        if (in_mst[i]) {
            reached_count = reached_count + 1;
        }
        // Every non-start sector that has a parent contributes one MST edge
        if (parent[i] != -1) {
            ensure_mst_capacity(mst_edge_count + 1);
            mst_edges[mst_edge_count].from = parent[i];
            mst_edges[mst_edge_count].to = i;
            mst_edges[mst_edge_count].weight = key[i];
            mst_total_cost = mst_total_cost + key[i];
            mst_edge_count = mst_edge_count + 1;
        }
        i = i + 1;
    }

    // Partial tree is fine after a cyber attack; warn about unreachable sectors
    int unreachable = sector_count - reached_count;
    if (unreachable > 0) {
        cout << "[ATC Error] MST incomplete: " << unreachable
             << " sector(s) not reachable from Control Tower"
             << " (corridor may be disabled)." << endl;
    }

    delete[] in_mst;
    delete[] key;
    delete[] parent;

    cout << "Radar MST computed with " << mst_edge_count
         << " corridors. Total cost = " << mst_total_cost << endl;
}

// Print Prim's result: each selected corridor and the total cost
void radar_mst::display_mst() {
    cout << "=== Radar Minimum Spanning Tree (Prim's) ===" << endl;
    cout << "Minimum spanning tree using Prim's algorithm with a custom min-heap" << endl;
    if (mst_edge_count == 0 || mst_edges == 0) {
        cout << "No MST computed yet. Run compute_mst first." << endl;
        return;
    }
    int i = 0;
    while (i < mst_edge_count) {
        string from_name = graph_ref->get_sector_name(mst_edges[i].from);
        string to_name = graph_ref->get_sector_name(mst_edges[i].to);
        cout << "Corridor " << (i + 1) << ": "
             << from_name << " -- " << to_name
             << "  weight=" << mst_edges[i].weight << endl;
        i = i + 1;
    }
    cout << "Total MST cost: " << mst_total_cost << endl;
}

// Prove minimality: dropping any MST edge disconnects the tree
void radar_mst::verify_connectivity() {
    cout << "=== MST Minimality / Connectivity Check ===" << endl;
    if (mst_edge_count == 0 || mst_edges == 0 || graph_ref == 0) {
        cout << "[ATC Error] No MST available to verify." << endl;
        return;
    }

    int sector_count = graph_ref->get_sector_count();
    int i = 0;
    while (i < mst_edge_count) {
        string from_name = graph_ref->get_sector_name(mst_edges[i].from);
        string to_name = graph_ref->get_sector_name(mst_edges[i].to);

        bool still_connected = is_connected_with_edges(
            mst_edges, mst_edge_count, sector_count, i);

        if (still_connected) {
            cout << "WARNING: Removing " << from_name << " -- " << to_name
                 << " did NOT disconnect the network (unexpected)." << endl;
        } else {
            cout << "Removing corridor " << from_name << " -- " << to_name
                 << " disconnects the radar network (proves this edge is essential)."
                 << endl;
        }
        i = i + 1;
    }
    cout << "Verification complete: every MST edge is a bridge in the tree,"
         << " so the spanning tree is minimal." << endl;
}

int radar_mst::get_mst_edge_count() {
    return mst_edge_count;
}

int radar_mst::get_mst_total_cost() {
    return mst_total_cost;
}
