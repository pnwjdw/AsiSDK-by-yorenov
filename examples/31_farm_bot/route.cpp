#include "route.hpp"

#include <algorithm>
#include <limits>
#include <numbers>
#include <tuple>

namespace farm {
namespace {

constexpr auto infinity = std::numeric_limits<float>::infinity();
constexpr float pi = std::numbers::pi_v<float>;

struct Curve {
    float offset;
    float slope;
    float second;
};

Curve shape(const Route& route, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto width = route.width;
    auto peak = route.apex;
    float scale = 1.0f;
    if (route.split > 0) {
        peak = 0.5f;
        if (t <= route.split) {
            scale = route.split;
            t /= scale;
        } else {
            scale = 1 - route.split;
            t = (t - route.split) / scale;
            width = -width;
        }
    }
    const bool rising = t <= peak;
    const float span = rising ? peak : 1 - peak;
    const float u = rising ? t / span : (1 - t) / span;
    const float offset = u * u * u * (10 + u * (-15 + 6 * u));
    const float derivative = 30 * u * u * (1 - u) * (1 - u);
    return {width * offset, width * derivative / (span * scale) * (rising ? 1 : -1),
        width * 60 * u * (1 - u) * (1 - 2 * u) / (span * span * scale * scale)};
}

std::optional<float> ground(Vec2 v, float z) {
    const auto value = asi::getGroundZFor3dCoord(v.x, v.y, z + 5);
    if (!value || !std::isfinite(*value)) return std::nullopt;
    return *value;
}

float clearance(const std::vector<Vec2>& players, Vec2 point) {
    float nearest = infinity;
    for (auto player : players) nearest = std::min(nearest, distance(player, point));
    return nearest;
}

bool clearOfPlayers(const std::vector<Vec2>& players, Vec2 start, Vec2 end) {
    const auto delta = end - start;
    const auto squaredLength = dot(delta, delta);
    for (auto player : players) {
        const auto relative = player - start;
        const auto t = squaredLength > 0 ? std::clamp(dot(relative, delta) / squaredLength, 0.0f, 1.0f) : 0.0f;
        const auto offset = relative - delta * t;
        constexpr float minimum = 1.05f * 1.05f;
        const auto endDelta = player - end;
        const auto finish = dot(endDelta, endDelta);
        const auto begin = dot(relative, relative);
        if (finish < minimum || (dot(offset, offset) < minimum && !(begin < minimum && t == 0 && finish > begin))) {
            return false;
        }
    }
    return true;
}

Vec2 ring(Vec2 center, float angle, float radius) {
    return center + Vec2{std::cos(angle), std::sin(angle)} * radius;
}

std::deque<Vec2> detourPath(const std::vector<Vec2>& players, Vec3 start, Vec2 goal, bool nearBed) {
    std::vector<Vec2> nodes{xy(start)};
    std::vector<float> goalClearance{0};
    const auto addGoal = [&](Vec2 point) {
        const auto free = clearance(players, point);
        if (free < 1.05f) return;
        nodes.push_back(point);
        goalClearance.push_back(free);
    };
    addGoal(goal);
    const auto radius = nearBed ? 0.85f : 1.5f;
    for (int i = 0; i < 16; ++i) addGoal(ring(goal, i * pi / 8, radius));
    if (nodes.size() == 1) return {};

    std::vector<std::pair<float, Vec2>> candidates;
    for (auto player : players) {
        const auto fromStart = distance(player, xy(start));
        const auto fromGoal = distance(player, goal);
        if (fromStart <= 7 || fromGoal <= 3) candidates.emplace_back(std::min(fromStart, fromGoal), player);
    }
    std::stable_sort(candidates.begin(), candidates.end(),
        [](const auto& a, const auto& b) { return a.first < b.first; });
    for (std::size_t j = 0; j < std::min<std::size_t>(6, candidates.size()); ++j) {
        for (int i = 0; i < 8; ++i) {
            const auto point = ring(candidates[j].second, i * pi / 4, 1.65f);
            if (clearance(players, point) >= 1.25f) nodes.push_back(point);
        }
    }

    const auto initialGround = ground(xy(start), start.z);
    const auto offset = initialGround ? start.z - *initialGround : 0.0f;
    std::vector<float> costs(nodes.size(), infinity);
    std::vector<std::size_t> previous(nodes.size());
    std::vector<bool> visited(nodes.size());
    costs.front() = 0;
    std::size_t best = 0;
    float bestCost = infinity;
    for (;;) {
        auto current = nodes.size();
        float cost = infinity;
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (!visited[i] && costs[i] < cost) {
                current = i;
                cost = costs[i];
            }
        }
        if (current == nodes.size() || cost > bestCost) break;
        visited[current] = true;
        if (current != 0 && current < goalClearance.size()) {
            const float score = cost + (nearBed ? (3 - std::min(3.0f, goalClearance[current])) * 2.5f : 0);
            if (score < bestCost) {
                best = current;
                bestCost = score;
            }
            continue;
        }
        const auto from = nodes[current];
        const auto height = initialGround ? ground(from, start.z) : std::optional(start.z);
        if (!height) continue;
        const float z = *height + offset;
        for (std::size_t next = 0; next < nodes.size(); ++next) {
            if (visited[next]) continue;
            const auto to = nodes[next];
            const float edge = distance(from, to);
            if (edge > 0.05f && cost + edge < costs[next] && clearOfPlayers(players, from, to) &&
                routeClear({from.x, from.y, z}, {to}, 0).value_or(false)) {
                costs[next] = cost + edge;
                previous[next] = current;
            }
        }
    }
    std::deque<Vec2> path;
    for (; best != 0; best = previous[best]) path.push_front(nodes[best]);
    return path;
}

}

float angleDelta(float target, float current) {
    const auto delta = std::fmod(target - current + 180, 360.0f);
    return (delta < 0 ? delta + 360 : delta) - 180;
}

float heading(Vec2 delta) {
    return asi::getHeadingFromVector2d(delta.x, delta.y).value_or(
        std::numeric_limits<float>::quiet_NaN());
}

Turn Turn::fromCamera() {
    const auto eye = asi::getActiveCameraCoordinates();
    const auto look = asi::getActiveCameraPointAt();
    if (eye && look) {
        const Vec2 delta{look->X - eye->X, look->Y - eye->Y};
        const auto horizontal = length(delta);
        if (horizontal > 0.01f) {
            const auto direction = farm::heading(delta);
            return {direction, std::atan((look->Z - eye->Z) / horizontal), 0, direction};
        }
    }
    const auto direction = asi::getCharHeading(asi::playerPed()).value_or(
        std::numeric_limits<float>::quiet_NaN());
    return {direction, 0, 0, direction};
}

void Turn::update(float desired, float distance, float dt) {
    if (dt <= 0) return;
    if (!filtered) {
        filtered = desired;
    } else {
        const auto delta = angleDelta(desired, *filtered);
        const auto blend = std::clamp((distance - 1.7f) / 1.8f, 0.0f, 1.0f);
        const auto tau = 0.015f + blend * blend * (3 - 2 * blend) * (0.055f + 0.07f * (1 - std::abs(delta) / 32));
        *filtered += std::abs(delta) >= 32 || distance <= 1.7f ? delta : delta * (1 - std::exp(-dt / tau));
    }
    const auto deadband = 0.35f + 0.50f * std::clamp((distance - 2) / 2, 0.0f, 1.0f);
    auto delta = angleDelta(*filtered, heading);
    if (std::abs(delta) < deadband && std::abs(velocity) < 3) delta = 0;
    constexpr float acceleration = 450;
    const auto speed = std::min({150.0f, std::sqrt(2 * acceleration * std::abs(delta)), std::abs(delta) * 4.5f});
    const auto target = delta < 0 ? -speed : speed;
    const auto nextVelocity = velocity + std::clamp(target - velocity, -acceleration * dt, acceleration * dt);
    const auto step = (velocity + nextVelocity) * 0.5f * dt;
    if ((delta * step > 0 && std::abs(step) >= std::abs(delta)) ||
        (std::abs(delta) < 0.08f && std::abs(nextVelocity) <= acceleration * dt)) {
        heading += delta;
        velocity = 0;
    } else {
        heading += step;
        velocity = nextVelocity;
    }
    if (std::abs(angleDelta(heading, lastCommand)) >= 0.05f) {
        (void)asi::setCameraPositionUnfixed(pitch, (heading - 90) * pi / 180).ok();
        lastCommand = heading;
    }
}

Route candidate(Vec2 start, Vec2 end, int number) {
    const auto delta = end - start;
    const auto span = length(delta);
    if (number == 1 || span < 1.8f || (number >= 1001 && span < 8)) return Route{0, 0.5f, 0, {end}};
    constexpr std::array apex{0.50f, 0.40f, 0.60f, 0.35f, 0.65f, 0.45f, 0.55f, 0.30f, 0.70f};
    constexpr std::array splits{0.45f, 0.475f, 0.50f, 0.525f, 0.55f};
    constexpr std::array strength{0.60f, 0.70f, 0.80f, 0.90f, 1.00f};
    const auto rank = (number - 2) / 2;
    const int tier = rank / static_cast<int>(apex.size());
    Route route;
    route.apex = apex[rank % apex.size()];
    const float side = number % 2 == 0 ? -1.0f : 1.0f;
    const auto limit = std::min({0.8f, span * 0.08f, span * std::min(route.apex, 1 - route.apex) * 0.16f});
    route.width = side * limit * (span < 3.5f ? std::min(1.0f, 0.35f + 0.65f * tier / 7)
                                             : 0.20f + 0.80f * tier / 55);
    int count = std::clamp(static_cast<int>(std::ceil(span / 0.85f)), 8, 40);
    if (number >= 1001) {
        const int variant = (number - 1001) / 2;
        route.apex = 0.5f;
        route.split = splits[variant];
        route.width = side * strength[variant] * std::min({0.35f, span * 0.035f,
            span * std::min(route.split, 1 - route.split) * 0.08f});
        count = std::max(count, 24);
    }
    route.points.reserve(count);
    const Vec2 normal{-delta.y / span, delta.x / span};
    for (int i = 1; i < count; ++i) {
        const auto t = static_cast<float>(i) / count;
        route.points.push_back(start + delta * t + normal * shape(route, t).offset);
    }
    route.points.push_back(end);
    return route;
}

std::optional<bool> routeClear(Vec3 start, const std::vector<Vec2>& path, float trim) {
    const auto base = ground(xy(start), start.z);
    if (!base || std::abs(start.z - *base) > 3) return std::nullopt;
    const auto offset = start.z - *base;
    float remaining = 0;
    auto from = xy(start);
    for (auto point : path) {
        remaining += distance(from, point);
        from = point;
    }
    from = xy(start);
    auto height = *base;
    for (auto to : path) {
        if (remaining <= trim) return true;
        const auto segment = distance(from, to);
        if (segment > 0 && remaining - segment < trim) to = from + (to - from) * ((remaining - trim) / segment);
        const int samples = std::clamp(static_cast<int>(std::ceil(distance(from, to) / 2)), 1, 4);
        const float previousHeight = height;
        for (int i = 1; i <= samples; ++i) {
            const auto h = ground(from + (to - from) * (static_cast<float>(i) / samples), height);
            if (!h) return std::nullopt;
            if (std::abs(*h - height) > 1.2f) return false;
            height = *h;
        }
        const auto clear = asi::isLineOfSightClear(from.x, from.y, previousHeight + offset,
            to.x, to.y, height + offset, true, true, false, true, false);
        if (!clear) return std::nullopt;
        if (!*clear) return false;
        remaining -= segment;
        from = to;
    }
    return true;
}

Vec2 aim(const Route& route, Vec2 start, Vec2 end, Vec2 point, float& progress, std::optional<float> speed) {
    const auto delta = end - start;
    const auto span = length(delta);
    if (span < 0.001f) {
        progress = 1;
        return end;
    }
    const auto forward = delta * (1 / span);
    const Vec2 normal{-forward.y, forward.x};
    const auto along = dot(point - start, forward);
    const auto projection = std::clamp(along / span, 0.0f, 1.0f);
    if (route.points.size() == 1) {
        progress = std::max(progress, projection);
        return end;
    }
    const auto offset = dot(point - start, normal);
    auto nearest = projection;
    const auto limit = std::min(0.18f, 1.2f / span);
    for (int i = 0; i < 4; ++i) {
        const auto curve = shape(route, nearest);
        const auto correction = ((span * nearest - along) * span + (curve.offset - offset) * curve.slope) /
            (span * span + curve.slope * curve.slope);
        nearest = std::clamp(nearest - std::clamp(correction, -0.06f, 0.06f),
            std::max(0.0f, projection - limit), std::min(1.0f, projection + limit));
    }
    progress = std::max(progress, nearest);
    const auto crossError = std::abs(offset - shape(route, progress).offset);
    auto lookahead = speed ? std::clamp(0.75f + *speed * 0.28f, 0.85f, 2.5f)
                           : std::clamp(span * 0.14f, 0.85f, 2.4f);
    float curvature = 0;
    for (int i = 0; i < 4; ++i) {
        const auto curve = shape(route, std::min(1.0f, progress + i * lookahead / (3 * span)));
        curvature = std::max(curvature, std::abs(span * curve.second) /
            std::pow(span * span + curve.slope * curve.slope, 1.5f));
    }
    lookahead = std::max({0.75f, lookahead / (1 + 1.3f * curvature), std::min(2.3f, crossError * 1.05f)});
    auto t = progress;
    for (int i = 0; i < 4; ++i) {
        const auto step = lookahead / (4 * std::hypot(span, shape(route, t).slope));
        t = std::min(1.0f, t + lookahead / (4 * std::hypot(span,
            shape(route, std::min(1.0f, t + step * 0.5f)).slope)));
    }
    t = std::min(1.0f, std::max(t, projection + 0.20f / span));
    return t >= 1 ? end : start + delta * t + normal * shape(route, t).offset;
}

std::vector<Vec2> nearbyPlayers(Vec3 start, Vec3 end) {
    std::vector<Vec2> players;
    for (const auto ped : asi::getAllChars()) {
        if (ped == asi::playerPed() || !asi::doesCharExist(ped).value_or(false) ||
            !asi::sampGetPlayerIdByCharHandle(ped)) continue;
        const auto point = position(ped);
        if (!point) continue;
        if ((std::abs(point->z - start.z) <= 2 && distance(xy(*point), xy(start)) <= 9) ||
            (std::abs(point->z - end.z) <= 2 && distance(xy(*point), xy(end)) <= 3)) {
            players.push_back(xy(*point));
        }
    }
    return players;
}

std::optional<Vec2> playerAim(const std::vector<Vec2>& players, Vec3 point, Vec2 target, Vec2 routeAim,
    Bypass& bypass, Tick now, bool& avoiding) {
    const auto start = xy(point);
    const auto remaining = distance(start, target);
    const bool nearBed = remaining <= 6;
    const auto delta = routeAim - start;
    const auto len = length(delta);
    const auto probe = len > 0.001f ? start + delta * (std::min(3.2f, remaining) / len) : start;
    if (!bypass.path.empty()) {
        while (!bypass.path.empty() && distance(start, bypass.path.front()) <= 0.40f) bypass.path.pop_front();
        if (!bypass.path.empty() && clearOfPlayers(players, start, bypass.path.front())) {
            avoiding = true;
            return bypass.path.front();
        }
        bypass = {};
    }
    const bool occupied = nearBed && clearance(players, target) < 2.2f;
    if (!occupied && clearOfPlayers(players, start, probe)) {
        bypass = {};
        avoiding = false;
        return routeAim;
    }
    avoiding = true;
    if (bypass.failedAt && now - *bypass.failedAt < 400) return std::nullopt;
    auto goal = target;
    if (!nearBed && len > 0.001f) goal = start + delta * (std::min(5.0f, remaining) / len);
    bypass.path = detourPath(players, point, goal, nearBed);
    if (bypass.path.empty()) {
        bypass.failedAt = now;
        return std::nullopt;
    }
    bypass.failedAt.reset();
    return bypass.path.front();
}

}
