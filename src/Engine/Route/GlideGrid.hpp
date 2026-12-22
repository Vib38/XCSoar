// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright The XCSoar Project

#pragma once

#include "Geo/GeoPoint.hpp"
#include "Geo/GeoVector.hpp"
#include "Terrain/RasterLocation.hpp"
#include "util/TrivialArray.hxx"

#include <array>
#include <cstdint>
#include <limits>
#include <vector>

class GlideGradient;
class RasterMap;

/**
 * Is a straight glide clear of terrain?  This looks at each terrain
 * pixel which is touched.  Unknown terrain is not clear.
 *
 * @param end the altitude is that after the glide
 */
[[gnu::pure]]
bool
IsGlideClear(const RasterMap &map, int safety_height,
             const AGeoPoint &start, const AGeoPoint &end) noexcept;

/**
 * The lowest altitude at the start of a straight glide which stays
 * clear of terrain and does not arrive too low.
 *
 * @param end the lowest arrival altitude
 * @param loss the height lost by this glide [m]
 * @param limit give up if the result is not lower than this
 * @return infinity if the limit was reached or if terrain is unknown
 */
[[gnu::pure]]
double
CalcGlideStartAltitude(const RasterMap &map, int safety_height,
                       const GeoPoint &start, const AGeoPoint &end,
                       double loss, double limit) noexcept;

/**
 * A grid of nodes around a location.  The nodes are aligned to terrain
 * pixels, with that location on one of them.
 *
 * The caller must hold a lease on the terrain.
 */
class TerrainGrid {
public:
  using Node = uint32_t;

  static constexpr float UNREACHED = std::numeric_limits<float>::infinity();

  /** Distances from the location [m]. */
  struct Area {
    double west, east, north, south;
  };

protected:
  using Offset = IntPoint2D;

  /**
   * The directions to go from a node.  With 16 of them, a path is at
   * most 3% longer than the shortest one.
   */
  static constexpr std::array<Offset, 16> NEIGHBOURS{{
    {1, 0}, {-1, 0}, {0, 1}, {0, -1},
    {1, 1}, {1, -1}, {-1, 1}, {-1, -1},
    {2, 1}, {2, -1}, {-2, 1}, {-2, -1},
    {1, 2}, {1, -2}, {-1, 2}, {-1, -2},
  }};

  const RasterMap &map;

  const int safety_height;

private:
  SignedRasterLocation start_pixel;

  /** Terrain pixels between two nodes. */
  Offset step;

  /** The position of the location in the grid. */
  Offset start_node;

  Offset size;

  /** The distance between two nodes [m]. */
  double node_width, node_height;

  /** Highest terrain around each node; negative: not yet calculated */
  std::vector<int> terrain;

public:
  /**
   * @param node_distance the preferred distance between two nodes [m]
   * @param max_nodes the distance is increased for larger areas
   */
  TerrainGrid(const RasterMap &map, int safety_height,
              const GeoPoint &start, const Area &area,
              double node_distance, unsigned max_nodes) noexcept;

  std::size_t GetNodeCount() const noexcept {
    return terrain.size();
  }

  Node GetStart() const noexcept {
    return start_node.y * size.x + start_node.x;
  }

  /** The terrain pixel of the first node. */
  SignedRasterLocation GetFirstPixel() const noexcept {
    return GetPixel(0);
  }

  /** Terrain pixels between two nodes. */
  IntPoint2D GetStep() const noexcept {
    return step;
  }

  IntPoint2D GetSize() const noexcept {
    return size;
  }

  using NodeList = TrivialArray<Node, 16>;

protected:
  /** The way from a node to one of the #NEIGHBOURS. */
  [[gnu::pure]]
  GeoVector GetNeighbourVector(std::size_t i) const noexcept;

  /** @return false if the neighbour is outside of the grid */
  bool GetNeighbour(Node node, Offset offset,
                    Node &neighbour) const noexcept;

  /**
   * Is all terrain in the whole area around this leg below the given
   * altitude?
   */
  bool IsAreaBelow(Node node, Offset offset, double altitude) noexcept;

  /**
   * Like IsGlideClear(), but much faster and stricter: it looks at the
   * highest terrain around each node which is touched.
   */
  bool IsLineClear(Node from, double from_altitude,
                   Node to, double to_altitude) noexcept;

  /** The location in the middle of the node's pixel. */
  [[gnu::pure]]
  GeoPoint GetCenter(Node node) const noexcept;

private:
  /** The highest terrain in the whole area around the node. */
  int GetTerrain(Node node) noexcept;

  SignedRasterLocation GetPixel(Node node) const noexcept;
};

/**
 * A grid around the aircraft, each node with the least height lost by
 * a glide which gets there around terrain.
 *
 * Memory usage is 12 bytes per node.
 */
class GlideGrid : public TerrainGrid {
  const AGeoPoint start;

  /** Height lost on the way to each of the #NEIGHBOURS. */
  std::array<float, NEIGHBOURS.size()> neighbour_loss;

  std::vector<float> loss;

  std::vector<Node> previous;

public:
  /**
   * @param node_distance the preferred distance between two nodes [m]
   * @param max_nodes the distance is increased for larger areas
   */
  GlideGrid(const RasterMap &map, const GlideGradient &gradient,
            int safety_height, const AGeoPoint &start, const Area &area,
            double node_distance, unsigned max_nodes) noexcept;

  /** @return the height lost up to here, or #UNREACHED */
  float GetLoss(Node node) const noexcept {
    return loss[node];
  }

  /**
   * @return the previous node on the best path to this one; it is not a
   * neighbour after Straighten()
   */
  Node GetPrevious(Node node) const noexcept {
    return previous[node];
  }

  /** @return the location and the altitude of the aircraft there */
  [[gnu::pure]]
  AGeoPoint GetPoint(Node node) const noexcept;

  /**
   * Try to skip the previous node on the way to this one, by gliding
   * straight from the one before.  If this is done for each node before
   * Expand(), the paths are not limited to the directions of the grid.
   * The check for terrain is a coarse one, which may miss a shortcut.
   */
  void Straighten(Node node, const GlideGradient &gradient) noexcept;

  /**
   * Try to glide from this node to all neighbours.
   *
   * @return each neighbour with a better path than before
   */
  NodeList Expand(Node node) noexcept;

private:
  bool IsLegClear(Node node, Offset offset, Node neighbour,
                  float new_loss) noexcept;
};

/**
 * A grid around the goal, each node with the lowest altitude from
 * which a glide gets to the goal around terrain.
 *
 * Memory usage is 12 bytes per node.
 */
class GlideStartGrid : public TerrainGrid {
  const AGeoPoint goal;

  /** Height lost on the way from each of the #NEIGHBOURS. */
  std::array<float, NEIGHBOURS.size()> neighbour_loss;

  std::vector<float> altitudes;

  std::vector<Node> next;

public:
  /**
   * @param goal the destination with its minimum arrival altitude
   */
  GlideStartGrid(const RasterMap &map, const GlideGradient &gradient,
                 int safety_height, const AGeoPoint &goal, const Area &area,
                 double node_distance, unsigned max_nodes) noexcept;

  /** @return the location and the lowest altitude there */
  [[gnu::pure]]
  AGeoPoint GetPoint(Node node) const noexcept;

  /** @return the lowest altitude at this node, or #UNREACHED */
  float GetAltitude(Node node) const noexcept {
    return altitudes[node];
  }

  /** @return the next node on the best path to the goal */
  Node GetNext(Node node) const noexcept {
    return next[node];
  }

  /**
   * Try to glide from all neighbours to this node.
   *
   * @param limit ignore higher altitudes
   * @return each neighbour with a lower altitude than before
   */
  NodeList Expand(Node node, double limit) noexcept;
};
