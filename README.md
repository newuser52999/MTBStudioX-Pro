
#version 430 core

// ============================================================================
// 12,000 Hz Unified 3D Rigid-Body & Coupled Spring-Damper Compute Shader
// ============================================================================
// Features:
//   - 12,000 Hz fixed timestep (dt = 83.333 microseconds)
//   - Ping-pong double-buffered std430 SSBOs (zero global race conditions)
//   - 3D translational dynamics (pos, vel, external force)
//   - 3D rotational dynamics via unit quaternions & angular velocity
//   - Nearest-neighbor coupled spring-damper forces (Hooke's law + damping)
//   - Holonomic distance constraint projection (J^T * lambda)
// ============================================================================

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

struct Body3D {
    vec4 pos_invMass;      // xyz = world position (m), w = inverse mass (1/kg; 0 = static)
    vec4 vel_damping;      // xyz = linear velocity (m/s), w = linear drag coefficient
    vec4 orientation;      // xyzw = unit quaternion (q.x, q.y, q.z, q.w)
    vec4 angVel_invInertia;// xyz = angular velocity (rad/s), w = scalar inverse inertia (1 / kg*m^2)
    vec4 extForce;         // xyz = external force (gravity, aero downforce, tire grip), w = unused
    vec4 extTorque;        // xyz = external torque (N*m), w = unused
};

// Ping-pong SSBOs: host swaps binding 0 and binding 1 each substep
layout(std430, binding = 0) readonly buffer ReadBodies {
    Body3D bodiesIn[];
};

layout(std430, binding = 1) writeonly buffer WriteBodies {
    Body3D bodiesOut[];
};

// Spring & Constraint Topology (1D chain / suspension link topology example)
uniform float u_stiffness;        // Spring stiffness k (N/m)
uniform float u_damping;          // Dashpot damping c (N*s/m)
uniform float u_restLength;       // Natural spring length L0 (m)
uniform float u_maxJointDist;     // Hard holonomic joint limit (m)
uniform float u_compliance;       // XPBD / constraint compliance alpha (m/N)
uniform uint  u_bodyCount;        // Total active bodies

// Fixed 12,000 Hz simulation step (83.33 microseconds)
const float DT = 1.0 / 12000.0;

// Helper: Quaternion multiplication (q1 * q2)
vec4 quatMul(vec4 q1, vec4 q2) {
    return vec4(
        q1.w * q2.x + q1.x * q2.w + q1.y * q2.z - q1.z * q2.y,
        q1.w * q2.y - q1.x * q2.z + q1.y * q2.w + q1.z * q2.x,
        q1.w * q2.z + q1.x * q2.y - q1.y * q2.x + q1.z * q2.w,
        q1.w * q2.w - q1.x * q2.x - q1.y * q2.y - q1.z * q2.z
    );
}

// Helper: Evaluate 3D Hookean spring + viscous damper force between body A and neighbor B
vec3 computeSpringDamperForce(vec3 posA, vec3 velA, vec3 posB, vec3 velB) {
    vec3 delta = posB - posA;
    float dist = length(delta);
    if (dist < 1e-6) return vec3(0.0);

    vec3 dir = delta / dist;
    float extension = dist - u_restLength;
    float relVel = dot(velB - velA, dir);

    float forceMag = (u_stiffness * extension) + (u_damping * relVel);
    return dir * forceMag;
}

void main() {
    uint i = gl_GlobalInvocationID.x;
    if (i >= u_bodyCount) return;

    Body3D self = bodiesIn[i];
    float invMass = self.pos_invMass.w;

    // Static / anchor body (invMass == 0): copy state unchanged
    if (invMass <= 0.0) {
        bodiesOut[i] = self;
        return;
    }

    vec3 pos = self.pos_invMass.xyz;
    vec3 vel = self.vel_damping.xyz;
    vec4 q   = normalize(self.orientation);
    vec3 omega = self.angVel_invInertia.xyz;
    float invI = self.angVel_invInertia.w;

    // ------------------------------------------------------------------------
    // 1. Accumulate External + Internal Coupled Forces (f_ext + f_int)
    // ------------------------------------------------------------------------
    vec3 totalForce = self.extForce.xyz;

    if (i > 0u) {
        Body3D left = bodiesIn[i - 1u];
        totalForce += computeSpringDamperForce(pos, vel, left.pos_invMass.xyz, left.vel_damping.xyz);
    }
    if (i + 1u < u_bodyCount) {
        Body3D right = bodiesIn[i + 1u];
        totalForce += computeSpringDamperForce(pos, vel, right.pos_invMass.xyz, right.vel_damping.xyz);
    }

    // ------------------------------------------------------------------------
    // 2. Semi-Implicit (Symplectic) Euler Integration (12,000 Hz)
    // ------------------------------------------------------------------------
    vec3 accel = totalForce * invMass;
    vel += accel * DT;
    vel *= max(0.0, 1.0 - self.vel_damping.w * DT); // Linear aerodynamic/viscous drag
    pos += vel * DT;

    // Rotational integration: omega_(n+1) = omega_n + (tau * invI) * dt
    vec3 angAccel = self.extTorque.xyz * invI;
    omega += angAccel * DT;

    // Quaternion kinematics: q_(n+1) = normalize(q_n + 0.5 * dt * [omega, 0] * q_n)
    vec4 omegaQuat = vec4(omega, 0.0);
    q = normalize(q + 0.5 * DT * quatMul(omegaQuat, q));

    // ------------------------------------------------------------------------
    // 3. Holonomic Distance Constraint Projection (J^T * lambda)
    //    Prevents suspension/joint tearing under extreme loads
    // ------------------------------------------------------------------------
    if (i > 0u && u_maxJointDist > 0.0) {
        Body3D anchor = bodiesIn[i - 1u];
        float w1 = invMass;
        float w2 = anchor.pos_invMass.w;
        float wSum = w1 + w2;

        vec3 diff = pos - anchor.pos_invMass.xyz;
        float dist = length(diff);

        if (dist > u_maxJointDist && dist > 1e-6 && wSum > 0.0) {
            vec3 n = diff / dist;
            float C = dist - u_maxJointDist; // Constraint violation C(q) > 0
            float alphaTilde = u_compliance / (DT * DT);
            float dLambda = -C / (wSum + alphaTilde);

            vec3 correction = n * (w1 * dLambda);
            pos += correction;
            vel += correction / DT; // Velocity-level consistency
        }
    }

    // ------------------------------------------------------------------------
    // 4. Write Updated State to Output Buffer
    // ------------------------------------------------------------------------
    Body3D nextState;
    nextState.pos_invMass       = vec4(pos, invMass);
    nextState.vel_damping       = vec4(vel, self.vel_damping.w);
    nextState.orientation       = q;
    nextState.angVel_invInertia = vec4(omega, invI);
    nextState.extForce          = self.extForce;
    nextState.extTorque         = self.extTorque;

    bodiesOut[i] = nextState;
}
#version 430 core
// =============================================================================
// 12,000 Hz 3D Sparse-Graph Vehicle Physics Compute Shader
// Extensions:
//   - Anti-Roll Bars (Sway Bars) coupling Left/Right suspension travel
//   - First-Order Transient Tire Relaxation Length ODEs (sigma_x, sigma_y)
//   - Combined-Slip Pacejka Magic Formula + RWD Viscous LSD Driveline
// =============================================================================

layout(local_size_x = 128, local_size_y = 1, local_size_z = 1) in;

struct BodyNode {
    vec4 posMass;       // xyz = world position (m), w = inverse mass (1/kg)
    vec4 velLin;        // xyz = linear velocity (m/s), w = linear damping (1/s)
    vec4 orientation;   // xyzw = unit quaternion (x, y, z, w)
    vec4 angVel;        // xyz = angular velocity (rad/s), w = inverse scalar inertia
    vec4 extForce;      // xyz = external force (N), w = flags (bit 0: pinned/kinematic)
};

struct SpringEdge {
    uint  neighborIdx;
    float restLength;
    float stiffness;
    float damping;
    float compliance;   // XPBD compliance alpha (0.0 = rigid)
    uint  edgeFlags;
    vec2  pad;
};

struct AntiRollBar {
    uint  leftWheelNode;     // Left unsprung hub BodyNode index
    uint  rightWheelNode;    // Right unsprung hub BodyNode index
    uint  leftChassisNode;   // Left upper strut mount BodyNode index
    uint  rightChassisNode;  // Right upper strut mount BodyNode index
    float restTravelDiff;    // Nominal suspension travel difference (m)
    float stiffness;         // Anti-roll torsional linear stiffness k_arb (N/m)
    float damping;           // Anti-roll rate damping c_arb (N*s/m)
    uint  enabled;
};

struct WheelTireState {
    uint  hubNodeIdx;        // Unsprung wheel hub BodyNode index
    uint  chassisNodeIdx;    // Reference sprung chassis node for orientation
    float wheelRadius;       // Unloaded tire radius R0 (m)
    float verticalStiff;     // Tire carcass vertical spring rate k_t (N/m)

    float verticalDamp;      // Tire carcass vertical damping c_t (N*s/m)
    float wheelInertia;      // Rotational inertia Iw (kg*m^2)
    float spinOmega;         // Wheel angular velocity omega (rad/s)
    float steerAngle;        // Steering angle delta (rad)

    float driveTorque;       // Applied axle drive torque (N*m)
    float brakeTorque;       // Applied brake caliper torque magnitude (N*m)
    float muPeak;            // Peak road-tire friction coefficient
    float pacejkaB;          // Stiffness factor B

    float pacejkaC;          // Shape factor C
    float pacejkaE;          // Curvature factor E
    float relaxLengthX;      // Longitudinal relaxation length sigma_x (m)
    float relaxLengthY;      // Lateral relaxation length sigma_y (m)

    float transientKappa;    // Dynamic longitudinal slip state kappa_dyn
    float transientAlpha;    // Dynamic lateral slip angle state alpha_dyn (rad)
    vec2  pad;
};

layout(std430, binding = 0) readonly buffer ReadNodes {
    BodyNode nodesIn[];
};

layout(std430, binding = 1) writeonly buffer WriteNodes {
    BodyNode nodesOut[];
};

layout(std430, binding = 2) readonly buffer EdgeOffsets {
    uint edgeOffsets[];
};

layout(std430, binding = 3) readonly buffer EdgeList {
    SpringEdge edges[];
};

layout(std430, binding = 4) buffer TireBuffer {
    WheelTireState tires[];
};

layout(std430, binding = 5) readonly buffer AntiRollBuffer {
    AntiRollBar arbs[];
};

uniform float u_dt;                 // 1.0 / 12000.0 s
uniform uint  u_numNodes;
uniform uint  u_numTires;
uniform uint  u_numARBs;
uniform vec3  u_gravity;            // (0.0, -9.80665, 0.0) m/s^2
uniform float u_groundHeight;       // Road plane elevation (m)
uniform float u_lsdLockingCoeff;    // Rear viscous LSD coupling (N*m*s/rad)
uniform int   u_rearLeftTireIdx;    // Index in tires[] (-1 if none)
uniform int   u_rearRightTireIdx;   // Index in tires[] (-1 if none)

vec4 quatMul(vec4 q1, vec4 q2) {
    return vec4(
        q1.w * q2.x + q1.x * q2.w + q1.y * q2.z - q1.z * q2.y,
        q1.w * q2.y - q1.x * q2.z + q1.y * q2.w + q1.z * q2.x,
        q1.w * q2.z + q1.x * q2.y - q1.y * q2.x + q1.z * q2.w,
        q1.w * q2.w - q1.x * q2.x - q1.y * q2.y - q1.z * q2.z
    );
}

vec3 quatRotate(vec4 q, vec3 v) {
    vec3 t = 2.0 * cross(q.xyz, v);
    return v + q.w * t + cross(q.xyz, t);
}

float pacejkaMagic(float slip, float B, float C, float D, float E) {
    float Bx = B * slip;
    return D * sin(C * atan(Bx - E * (Bx - atan(Bx))));
}

// Evaluate anti-roll bar reaction force acting on nodeIdx
vec3 computeAntiRollForces(uint nodeIdx) {
    vec3 fArbTotal = vec3(0.0);

    for (uint a = 0u; a < u_numARBs; ++a) {
        AntiRollBar arb = arbs[a];
        if (arb.enabled == 0u) continue;

        bool isRelevant = (nodeIdx == arb.leftWheelNode)   ||
                          (nodeIdx == arb.rightWheelNode)  ||
                          (nodeIdx == arb.leftChassisNode) ||
                          (nodeIdx == arb.rightChassisNode);
        if (!isRelevant) continue;

        BodyNode wL = nodesIn[arb.leftWheelNode];
        BodyNode wR = nodesIn[arb.rightWheelNode];
        BodyNode cL = nodesIn[arb.leftChassisNode];
        BodyNode cR = nodesIn[arb.rightChassisNode];

        // Suspension strut axes (chassis mount -> wheel hub)
        vec3 deltaL = wL.posMass.xyz - cL.posMass.xyz;
        vec3 deltaR = wR.posMass.xyz - cR.posMass.xyz;
        float lenL = max(length(deltaL), 1e-5);
        float lenR = max(length(deltaR), 1e-5);
        vec3 dirL = deltaL / lenL;
        vec3 dirR = deltaR / lenR;

        // Relative compression velocities along each strut axis
        float velL = dot(wL.velLin.xyz - cL.velLin.xyz, dirL);
        float velR = dot(wR.velLin.xyz - cR.velLin.xyz, dirR);

        // Differential suspension travel (roll warp)
        float travelDiff = (lenL - lenR) - arb.restTravelDiff;
        float rateDiff   = velL - velR;

        // Restoring ARB force magnitude: resists unequal compression
        float fMag = arb.stiffness * travelDiff + arb.damping * rateDiff;

        if (nodeIdx == arb.leftWheelNode) {
            fArbTotal -= fMag * dirL;
        } else if (nodeIdx == arb.leftChassisNode) {
            fArbTotal += fMag * dirL;
        } else if (nodeIdx == arb.rightWheelNode) {
            fArbTotal += fMag * dirR;
        } else if (nodeIdx == arb.rightChassisNode) {
            fArbTotal -= fMag * dirR;
        }
    }

    return fArbTotal;
}

// Compute combined-slip tire force with first-order transient relaxation length ODEs
// and update WheelTireState spin & transient slip states when owned by hubNodeIdx
vec3 computeTireForcesAndStep(uint hubNodeIdx, BodyNode hubNode) {
    vec3 totalTireForce = vec3(0.0);

    for (uint t = 0u; t < u_numTires; ++t) {
        if (tires[t].hubNodeIdx != hubNodeIdx) continue;

        WheelTireState wt = tires[t];
        float bottomY = hubNode.posMass.y - wt.wheelRadius;
        float deflection = u_groundHeight - bottomY;

        // Chassis orientation defines wheel heading frame
        BodyNode chassis = nodesIn[wt.chassisNodeIdx];
        vec3 fwdChassis   = normalize(quatRotate(chassis.orientation, vec3(0.0, 0.0, 1.0)));
        vec3 rightChassis = normalize(quatRotate(chassis.orientation, vec3(1.0, 0.0, 0.0)));

        // Project onto horizontal road plane and rotate by steering angle
        vec3 fwdFlat   = normalize(vec3(fwdChassis.x, 0.0, fwdChassis.z) + vec3(0.0, 0.0, 1e-6));
        vec3 rightFlat = normalize(vec3(rightChassis.x, 0.0, rightChassis.z) + vec3(1e-6, 0.0, 0.0));

        float c = cos(wt.steerAngle);
        float s = sin(wt.steerAngle);
        vec3 wheelFwd   = fwdFlat * c + rightFlat * s;
        vec3 wheelRight = -fwdFlat * s + rightFlat * c;

        // Contact patch velocity
        vec3 vHub = hubNode.velLin.xyz;
        float vx = dot(vHub, wheelFwd);
        float vy = dot(vHub, wheelRight);
        float vAbs = abs(vx);

        // Effective rolling radius under vertical carcass deflection
        float rEff = max(wt.wheelRadius - 0.33 * max(deflection, 0.0), 0.10);

        // Steady-state kinematic slip targets
        float vReg = max(vAbs, 0.35);
        float vSpin = wt.spinOmega * rEff;
        float kappaSteady = clamp((vSpin - vx) / vReg, -1.5, 1.5);
        float alphaSteady = -atan(vy, vReg);

        // First-order transient relaxation length ODEs:
        //   sigma_x * d(kappa_dyn)/dt + |vx| * kappa_dyn = |vx| * kappa_steady
        //   sigma_y * d(alpha_dyn)/dt + |vx| * alpha_dyn = |vx| * alpha_steady
        // Using exact exponential Euler step for unconditional stability at 12 kHz:
        float vRelax = max(vAbs, 0.25);
        float sigX = max(wt.relaxLengthX, 0.01);
        float sigY = max(wt.relaxLengthY, 0.01);

        float decayX = exp(-(vRelax / sigX) * u_dt);
        float decayY = exp(-(vRelax / sigY) * u_dt);

        float kappaDyn = (deflection > 0.0)
            ? (kappaSteady + (wt.transientKappa - kappaSteady) * decayX)
            : (wt.transientKappa * exp(-25.0 * u_dt));

        float alphaDyn = (deflection > 0.0)
            ? (alphaSteady + (wt.transientAlpha - alphaSteady) * decayY)
            : (wt.transientAlpha * exp(-25.0 * u_dt));

        float Fx = 0.0;
        float Fy = 0.0;
        float Fz = 0.0;

        if (deflection > 0.0) {
            Fz = max(0.0, wt.verticalStiff * deflection - wt.verticalDamp * vHub.y);

            if (Fz > 1e-3) {
                float D = wt.muPeak * Fz;
                float FxRaw = pacejkaMagic(kappaDyn, wt.pacejkaB, wt.pacejkaC, D, wt.pacejkaE);
                float FyRaw = pacejkaMagic(alphaDyn, wt.pacejkaB * 0.92, wt.pacejkaC, D, wt.pacejkaE);

                // Friction ellipse normalization
                float mag = hypot(FxRaw, FyRaw);
                if (mag > D && mag > 1e-5) {
                    float scale = D / mag;
                    FxRaw *= scale;
                    FyRaw *= scale;
                }

                Fx = FxRaw;
                Fy = FyRaw;
                totalTireForce += wheelFwd * Fx + wheelRight * Fy + vec3(0.0, Fz, 0.0);
            }
        }

        // Viscous Limited-Slip Differential (LSD) torque transfer across rear axle
        float lsdTorque = 0.0;
        if (u_rearLeftTireIdx >= 0 && u_rearRightTireIdx >= 0) {
            if (int(t) == u_rearLeftTireIdx) {
                float omegaR = tires[u_rearRightTireIdx].spinOmega;
                lsdTorque = u_lsdLockingCoeff * (omegaR - wt.spinOmega);
            } else if (int(t) == u_rearRightTireIdx) {
                float omegaL = tires[u_rearLeftTireIdx].spinOmega;
                lsdTorque = u_lsdLockingCoeff * (omegaL - wt.spinOmega);
            }
        }

        // Smooth tanh brake torque opposition around zero wheel speed
        float brakeDir = -tanh(wt.spinOmega * 2.5);
        float netBrakeTorque = wt.brakeTorque * brakeDir;

        // Wheel rotational dynamics integration
        float netWheelTorque = wt.driveTorque + lsdTorque + netBrakeTorque - Fx * rEff;
        float nextOmega = wt.spinOmega + (netWheelTorque / max(wt.wheelInertia, 1e-4)) * u_dt;

        // Persist updated wheel & transient slip state
        tires[t].spinOmega      = nextOmega;
        tires[t].transientKappa = kappaDyn;
        tires[t].transientAlpha = alphaDyn;
    }

    return totalTireForce;
}

void main() {
    uint idx = gl_GlobalInvocationID.x;
    if (idx >= u_numNodes) return;

    BodyNode self = nodesIn[idx];
    float invMass = self.posMass.w;
    uint flags = floatBitsToUint(self.extForce.w);

    // Pinned or zero-inverse-mass anchor nodes remain stationary
    if (invMass <= 0.0 || (flags & 1u) != 0u) {
        nodesOut[idx] = self;
        return;
    }

    vec3 pos = self.posMass.xyz;
    vec3 vel = self.velLin.xyz;
    float mass = 1.0 / invMass;

    // 1. External + gravitational forces
    vec3 forceAccum = self.extForce.xyz + mass * u_gravity;

    // 2. Sparse-graph structural & suspension spring-damper forces
    uint startEdge = edgeOffsets[idx];
    uint endEdge   = edgeOffsets[idx + 1u];
    vec3 xpbdPosCorr = vec3(0.0);

    for (uint e = startEdge; e < endEdge; ++e) {
        SpringEdge edge = edges[e];
        BodyNode nbr = nodesIn[edge.neighborIdx];

        vec3 delta = nbr.posMass.xyz - pos;
        float dist = length(delta);
        if (dist < 1e-6) continue;

        vec3 dir = delta / dist;
        float stretch = dist - edge.restLength;
        float relVel = dot(nbr.velLin.xyz - vel, dir);

        // Hookean spring + axial viscous damper
        forceAccum += (edge.stiffness * stretch + edge.damping * relVel) * dir;

        // XPBD compliant distance projection
        float wSum = invMass + nbr.posMass.w;
        if (wSum > 0.0) {
            float alphaTilde = edge.compliance / (u_dt * u_dt);
            float dLambda = stretch / (wSum + alphaTilde);
            xpbdPosCorr += invMass * dLambda * dir;
        }
    }

    // 3. Anti-roll bar (sway bar) coupling forces
    forceAccum += computeAntiRollForces(idx);

    // 4. Tire carcass, transient relaxation ODEs, and driveline forces
    forceAccum += computeTireForcesAndStep(idx, self);

    // 5. Semi-Implicit (Symplectic) Euler velocity & position update
    vec3 nextVel = vel * max(0.0, 1.0 - self.velLin.w * u_dt) + (forceAccum * invMass) * u_dt;
    vec3 nextPos = pos + nextVel * u_dt + 0.5 * xpbdPosCorr;

    // Chassis belly-pan ground contact floor
    if (nextPos.y < u_groundHeight + 0.08) {
        nextPos.y = u_groundHeight + 0.08;
        if (nextVel.y < 0.0) {
            nextVel.y = 0.0;
        }
        nextVel.xz *= max(0.0, 1.0 - 8.0 * u_dt);
    }

    // 6. Unit quaternion rotational integration
    vec3 omega = self.angVel.xyz;
    vec4 q = self.orientation;
    vec4 omegaQuat = vec4(omega, 0.0);
    vec4 nextQ = normalize(q + 0.5 * u_dt * quatMul(omegaQuat, q));

    BodyNode outNode;
    outNode.posMass     = vec4(nextPos, invMass);
    outNode.velLin      = vec4(nextVel, self.velLin.w);
    outNode.orientation = nextQ;
    outNode.angVel      = self.angVel;
    outNode.extForce    = self.extForce;

    nodesOut[idx] = outNode;
}#version 430 core

// ============================================================================
// 12,000 Hz 3D Sparse-Graph Coupled Rigid/Soft-Body Compute Shader
// Supports arbitrary mesh, vehicle chassis, and multi-link suspension topologies
// via Compressed Sparse Row (CSR) edge adjacency buffers.
// ============================================================================

layout(local_size_x = 256, local_size_y = 1, local_size_z = 1) in;

struct Body {
    vec4 posMass;       // xyz: world position (m), w: mass (kg)
    vec4 velInvMass;    // xyz: linear velocity (m/s), w: inverse mass (1/kg)
    vec4 orientation;   // xyzw: unit quaternion
    vec4 angVelInvI;    // xyz: angular velocity (rad/s), w: inverse scalar inertia
    vec4 forceExt;      // xyz: external force (N), w: padding
};

struct SpringEdge {
    uint neighborIdx;   // Target Body index
    float stiffness;    // Hookean spring constant k (N/m)
    float damping;      // Viscous damping c (N*s/m)
    float restLength;   // Equilibrium distance L0 (m)
};

// Ping-Pong Double-Buffered Body State SSBOs
layout(std430, binding = 0) readonly buffer BodyInBuffer {
    Body bodiesIn[];
};

layout(std430, binding = 1) writeonly buffer BodyOutBuffer {
    Body bodiesOut[];
};

// Compressed Sparse Row (CSR) Graph Topology SSBOs
layout(std430, binding = 2) readonly buffer EdgeOffsetsBuffer {
    uint edgeOffsets[]; // Length: u_numBodies + 1
};

layout(std430, binding = 3) readonly buffer EdgeListBuffer {
    SpringEdge edges[]; // Length: total directed edges
};

uniform float u_dt;             // 1.0 / 12000.0 = 8.333333e-5 s
uniform uint  u_numBodies;
uniform vec3  u_gravity;        // e.g., vec3(0.0, -9.81, 0.0)
uniform float u_xpbdCompliance; // Inverse stiffness alpha_tilde = alpha / (dt^2)

vec4 quatMul(vec4 q1, vec4 q2) {
    return vec4(
        q1.w * q2.x + q1.x * q2.w + q1.y * q2.z - q1.z * q2.y,
        q1.w * q2.y - q1.x * q2.z + q1.y * q2.w + q1.z * q2.x,
        q1.w * q2.z + q1.x * q2.y - q1.y * q2.x + q1.z * q2.w,
        q1.w * q2.w - q1.x * q2.x - q1.y * q2.y - q1.z * q2.z
    );
}

void main() {
    uint idx = gl_GlobalInvocationID.x;
    if (idx >= u_numBodies) {
        return;
    }

    Body b = bodiesIn[idx];
    float invMass = b.velInvMass.w;

    // Static / kinematic anchor node (invMass == 0)
    if (invMass <= 0.0) {
        bodiesOut[idx] = b;
        return;
    }

    vec3 pos = b.posMass.xyz;
    vec3 vel = b.velInvMass.xyz;
    float mass = b.posMass.w;

    // 1. Accumulate external forces (gravity + aerodynamic/tire loads)
    vec3 totalForce = b.forceExt.xyz + (u_gravity * mass);

    // 2. Traverse CSR adjacency list for arbitrary graph spring-damper forces
    uint startEdge = edgeOffsets[idx];
    uint endEdge   = edgeOffsets[idx + 1];

    for (uint e = startEdge; e < endEdge; ++e) {
        SpringEdge edge = edges[e];
        Body neighbor = bodiesIn[edge.neighborIdx];

        vec3 delta = neighbor.posMass.xyz - pos;
        float dist = length(delta);

        if (dist > 1e-6) {
            vec3 dir = delta / dist;
            float stretch = dist - edge.restLength;
            float relVel = dot(neighbor.velInvMass.xyz - vel, dir);

            float fSpring = edge.stiffness * stretch;
            float fDamper = edge.damping * relVel;
            totalForce += (fSpring + fDamper) * dir;
        }
    }

    // 3. Semi-Implicit (Symplectic) Euler Velocity & Position Integration
    vec3 acc = totalForce * invMass;
    vec3 newVel = vel + acc * u_dt;
    vec3 newPos = pos + newVel * u_dt;

    // 4. XPBD Holonomic Distance Projection across graph edges
    for (uint e = startEdge; e < endEdge; ++e) {
        SpringEdge edge = edges[e];
        Body neighbor = bodiesIn[edge.neighborIdx];
        float nInvMass = neighbor.velInvMass.w;
        float wSum = invMass + nInvMass;

        if (wSum > 1e-7) {
            vec3 delta = newPos - neighbor.posMass.xyz;
            float dist = length(delta);
            if (dist > 1e-6) {
                float C = dist - edge.restLength;
                float dLambda = -C / (wSum + u_xpbdCompliance);
                vec3 corr = (dLambda * invMass) * (delta / dist);
                newPos += corr;
                newVel += corr / u_dt;
            }
        }
    }

    // 5. Quaternion Rotational Kinematics Integration
    vec4 q = b.orientation;
    vec4 omegaQuat = vec4(b.angVelInvI.xyz, 0.0);
    vec4 qDot = 0.5 * quatMul(omegaQuat, q);
    vec4 newQ = normalize(q + qDot * u_dt);

    // 6. Write updated state to output SSBO
    Body outBody;
    outBody.posMass     = vec4(newPos, mass);
    outBody.velInvMass  = vec4(newVel, invMass);
    outBody.orientation = newQ;
    outBody.angVelInvI  = b.angVelInvI;
    outBody.forceExt    = b.forceExt;

    bodiesOut[idx] = outBody;
}

