#include "entityweaver.hpp"
#include "entityPlayer1.hpp"
#include "game.hpp"
#include "players.hpp"

entityWeaver::entityWeaver()
    : entity()
{
    mScale = 1.5;
    mRadius = 2.4;

    mScoreValue = 100;

    mType = ENTITY_TYPE_WEAVER;
    setState(ENTITY_STATE_INACTIVE);

    mAnimationIndex = 0;

    // 128, 255, 142
    mPen = vector::pen(.3, 1, .35, .5, 12);

    int i = 0;

    mModel.mVertexList.resize(8);
    mModel.mVertexList[i++] = Point3d(0, 1);
    mModel.mVertexList[i++] = Point3d(1, 0);
    mModel.mVertexList[i++] = Point3d(0, -1);
    mModel.mVertexList[i++] = Point3d(-1, 0);
    mModel.mVertexList[i++] = Point3d(-1, 1);
    mModel.mVertexList[i++] = Point3d(1, 1);
    mModel.mVertexList[i++] = Point3d(1, -1);
    mModel.mVertexList[i++] = Point3d(-1, -1);

    i = 0;

    mModel.mEdgeList.resize(8);
    mModel.mEdgeList[i].from = 0;
    mModel.mEdgeList[i++].to = 1;
    mModel.mEdgeList[i].from = 1;
    mModel.mEdgeList[i++].to = 2;
    mModel.mEdgeList[i].from = 2;
    mModel.mEdgeList[i++].to = 3;
    mModel.mEdgeList[i].from = 3;
    mModel.mEdgeList[i++].to = 0;
    mModel.mEdgeList[i].from = 4;
    mModel.mEdgeList[i++].to = 5;
    mModel.mEdgeList[i].from = 5;
    mModel.mEdgeList[i++].to = 6;
    mModel.mEdgeList[i].from = 6;
    mModel.mEdgeList[i++].to = 7;
    mModel.mEdgeList[i].from = 7;
    mModel.mEdgeList[i++].to = 4;
}

void entityWeaver::run()
{
    if (this->getEnabled()) {
        // Check missiles from every joined player. The original executable's
        // Weaver behavior is shared across the co-op player set; looking only
        // at player one made the AI ignore the other three firing lanes.
        player* playerList[] = {
            theGame->getPlayer1(), theGame->getPlayer2(),
            theGame->getPlayer3(), theGame->getPlayer4()
        };
        for (player* playerRef: playerList) {
            if (!playerRef->mJoined) {
                continue;
            }
            for (const entityPlayerMissile& missile: playerRef->missiles) {
                if (missile.getEnabled()) {
                    const float angle = mathutils::calculate2dAngle(missile.getPos(), mPos);
                    const float missileAngle = mathutils::calculate2dAngle(Point3d(0, 0, 0), missile.getSpeed());
                    const float diff = mathutils::diffAngles(angle, missileAngle);

                    if (fabs(diff) < 1) {
                        const float distance = mathutils::calculate2dDistance(missile.getPos(), mPos);
                        if (distance < 25) {
                            // Run away from the missile while preserving the
                            // original lateral dodge direction.
                            player* target = theGame->mPlayers->getPlayerClosestToPosition(mPos);
                            const float playerAngle = mathutils::calculate2dAngle(mPos, target->getPos());
                            Point3d moveVector(.8, diff > 0 ? 1.1 : -1.1, 0);
                            moveVector = mathutils::rotate2dPoint(moveVector, playerAngle + mathutils::DegreesToRads(180));
                            moveVector = mathutils::clamp2dVector(moveVector, .06);
                            mDrift += moveVector;
                        }
                    }
                }
            }
        }

        // Seek the player
        float angle = mathutils::calculate2dAngle(mPos, theGame->mPlayers->getPlayerClosestToPosition(mPos)->getPos());
        Point3d moveVector(1, 0, 0);
        moveVector = mathutils::rotate2dPoint(moveVector, angle);
        moveVector = mathutils::clamp2dVector(moveVector, .05);
        mSpeed += moveVector;
        mSpeed = mathutils::clamp2dVector(mSpeed, .4 * mAggression);

        mSpeed *= .95;
    }

    entity::run();
}

void entityWeaver::spawnTransition()
{
    entity::spawnTransition();
    mRotationRate = -.06;
    theGame->mSound->playTrack(SOUNDID_ENEMYSPAWN3);
}
