#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PhysicTypes.h"
#include "ObjectWaveSpawner.generated.h"

class AFlyingObjectBase;
class UDataTable;

/**
 * 상·중·하 3단 고도에서 날아오는 오브젝트를 스폰하고 오브젝트 풀링으로 관리하는 매니저 클래스.
 * DataTable 기반 패턴과 프로시저럴 도미노/리듬 패턴 생성기를 모두 지원합니다.
 */
UCLASS()
class PHYSIC_API AObjectWaveSpawner : public AActor
{
	GENERATED_BODY()

public:
	AObjectWaveSpawner();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** 라운드 시작 또는 재시작 시 모든 활성 오브젝트를 회수하고 웨이브를 초기화합니다. */
	void ResetAndStartWaves();

	/** 비활성화된 오브젝트를 풀로 반환합니다. */
	void ReturnObjectToPool(AFlyingObjectBase* ObjectActor);

	/** 현재 월드에서 비행 중인 활성 오브젝트 목록 반환 */
	const TArray<TObjectPtr<AFlyingObjectBase>>& GetActiveObjects() const { return ActiveObjects; }

	/** 선택적 DataTable 웨이브 데이터 (미할당 시 내장 프로시저럴 리듬/연쇄 패턴 큐 자동 생성) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Physic|Wave")
	TObjectPtr<UDataTable> WaveDataTable;

private:
	void PrewarmObjectPool(int32 PoolCount = 32);
	AFlyingObjectBase* AcquirePooledObject();
	void SpawnFromNextWaveRow();
	void RefillProceduralWaveQueue(int32 CurrentWaveLevel);

	UPROPERTY()
	TArray<TObjectPtr<AFlyingObjectBase>> InactiveObjectPool;

	UPROPERTY()
	TArray<TObjectPtr<AFlyingObjectBase>> ActiveObjects;

	TArray<FFlyingObjectWaveRow> PendingWaveQueue;
	int32 DataTableRowIndex = 0;
	float NextSpawnTimer = 1.0f;
	int32 GeneratedPatternCounter = 0;
};

