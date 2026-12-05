//================================
// 衝突判定に使う型と関数の宣言（バージョン1.0）
//================================
#pragma once

#include <simplemath.h>

/// @brief 3次元の基本形状と交差・距離・位置候補の計算を提供する。
/// @details 座標と半径は同じ距離単位で扱う。XZ専用のCCD幾何とは異なり、ここでは原則として3成分を使う。
/// @note 入力の有限性、形状の正規化や退化を一括検証しない。接線や境界の扱い、出力更新条件は各overloadで確認する。
namespace Collision
{
	/// @brief 通過点と方向で表す無限直線。
	/// @note 方向は自動正規化せず、正方向だけの半直線としても制限しない。
	struct Line {
		DirectX::SimpleMath::Vector3 point; ///< @brief 直線が通る1点（距離単位）。
		DirectX::SimpleMath::Vector3 vec; ///< @brief 直線の方向とパラメーター尺度を表すベクトル。自動正規化しない。
	};

	/// @brief 点と法線で表す無限平面。
	/// @note 法線の非零・単位長は自動補正しない。距離比較に必要な条件は各APIに従う。
	struct Plane {
		DirectX::SimpleMath::Vector3 point; ///< @brief 平面上の1点（距離単位）。
		DirectX::SimpleMath::Vector3 normal; ///< @brief 平面法線。零ベクトルは避け、距離比較では単位長を用いる。
	};

	/// @brief 始点と終点の間を表す有限線分。
	/// @note ゼロ長の扱いはAPIごとに異なる。
	struct Segment {
		DirectX::SimpleMath::Vector3 start; ///< @brief 線分の始点（距離単位）。
		DirectX::SimpleMath::Vector3 end; ///< @brief 線分の終点（距離単位）。
	};

	/// @brief 3つの変更不可の頂点で表す三角形。
	/// @note 三角形の法線を使うAPIには非退化の頂点配置が必要。頂点の順序が法線方向を決める。
	struct Polygon {
		const DirectX::SimpleMath::Vector3 p0; ///< @brief 三角形の第0頂点（距離単位）。
		const DirectX::SimpleMath::Vector3 p1; ///< @brief 三角形の第1頂点（距離単位）。
		const DirectX::SimpleMath::Vector3 p2; ///< @brief 三角形の第2頂点（距離単位）。
	};

	/// @brief 中心と半径で表す球。
	/// @note 半径は0以上とし、値型自身による補正や検証は行わない。
	struct Sphere {
		DirectX::SimpleMath::Vector3 center; ///< @brief 球の中心位置（距離単位）。
		float radius; ///< @brief 球の半径（距離単位、0以上）。
	};

	/// @brief 各軸の最小・最大座標で表す軸平行ボックス。
	/// @note 各軸でmin <= maxの順序を保つ。値型自身は逆転した境界を補正しない。
	struct AABB {
		/// @brief 各軸の下限座標（距離単位）。
		DirectX::SimpleMath::Vector3 min;
		/// @brief 各軸の上限座標（距離単位）。
		DirectX::SimpleMath::Vector3 max;
	};

	//当たり判定
	/// @brief 無限直線が平面と交差するか、平面上にあるかを調べる。
	/// @param[in] line 通過点と方向で表す無限直線。
	/// @param[in] plane 平面上の点と非零法線で表す平面。
	/// @return 通過点が平面上、または方向と法線の内積が非零ならtrue。
	/// @note 前後方向や移動区間は制限しない。平行でも同一平面上ならtrueで、比較に許容誤差は使わない。
	bool CheckHit(const Line& line, const Plane& plane); //線(無限の長さ)と平面(無限の大きさ)
	/// @brief 線分の両端の符号から平面との交差・接触を調べる。
	/// @param[in] segment 有限区間の両端。
	/// @param[in] plane 非零法線を持つ平面。
	/// @return 両端の符号付き内積の積が0以下ならtrue。
	/// @note 平面上の端点と共面線分を含む。ゼロ長でもその点が平面上ならtrueになる。
	bool CheckHit(const Segment& segment, const Plane& plane); //線分と平面(無限の大きさ)
	/// @brief 無限直線と三角形の交差を調べる。
	/// @param[in] line 通過点と非零方向を持つ直線。
	/// @param[in] polygon 非退化の三角形。
	/// @return 平面との交点が三角形の内部または辺・頂点上ならtrue。
	/// @details 接触点を出力する同名overloadへ委譲する。直線方向と単位法線の内積の絶対値が1e-6未満なら、共面の場合もfalse。
	/// @note 直線のパラメーターを正方向や有限区間へ制限しない。
	bool CheckHit(const Line& line, const Polygon& polygon); //線(無限の長さ)とポリゴン
	/// @brief 無限直線と三角形の交差を調べ、平面との交点を出力する。
	/// @param[in] line 通過点と非零方向を持つ直線。
	/// @param[in] polygon 非退化の三角形。
	/// @param[out] contact 平面と平行と判定した場合は不変。それ以外は、三角形外でfalseになる場合も平面との交点を代入する。
	/// @return 平面との交点が三角形の内部または辺・頂点上ならtrue。
	/// @details 方向と単位法線の内積の絶対値が1e-6未満なら、共面を含めてfalse。交点のパラメーターは負値や任意の大きさを許す。
	/// @note 方向ベクトルの長さによって絶対しきい値の影響は変わる。contactの更新だけで交差成立と判断しない。
	bool CheckHit(const Line& line, const Polygon& polygon, DirectX::SimpleMath::Vector3& contact); //同上
	/// @brief 有限線分と三角形の交差を調べる。
	/// @param[in] segment 交点を始点から終点までに制限する線分。
	/// @param[in] polygon 非退化の三角形。
	/// @return 平面交差の係数が0から1で、交点が三角形の内部または辺・頂点上ならtrue。
	/// @details 接触点を出力する同名overloadへ委譲する。端点での交差も含む。
	/// @note 共面線分やゼロ長線分の重なりを解く処理はなく、平面交点の分母が0になる場合の専用保護もない。
	bool CheckHit(const Segment& segment, const Polygon& polygon); //線分とポリゴン
	/// @brief 有限線分と三角形の交差を調べ、交点候補を出力する。
	/// @param[in] segment 交点を始点から終点までに制限する線分。
	/// @param[in] polygon 非退化の三角形。
	/// @param[out] contact 平面交差の係数が0から1なら代入する。その後の三角形内判定がfalseでも変更される。それ以前の不成立では不変。
	/// @return 平面交差の係数が0から1で、交点が三角形の内部または辺・頂点上ならtrue。
	/// @note 共面・ゼロ長線分に対する特別な交差処理はなく、平面交点の分母0を明示的に防いでいない。
	bool CheckHit(const Segment& segment, const Polygon& polygon, DirectX::SimpleMath::Vector3& contact); //同上
	/// @brief 球中心の平面距離の計算値と半径を比較する。
	/// @param[in] sphere 半径0以上の球。
	/// @param[in] plane 非零の法線を持つ平面。幾何学的距離の比較には単位法線を渡す。
	/// @return DistancePointToPlane()の計算値が半径以下ならtrue。等号の接線接触を含む。
	/// @note 距離実装はabs(dot/n二乗)で、非単位法線では通常の距離と一致しない。入力形状は変更しない。
	bool CheckHit(const Sphere& sphere, const Plane& plane); //球体と平面(無限の大きさ)
	/// @brief 球と三角形の面・辺への接触を調べる。
	/// @param[in] sphere 半径0以上の球。
	/// @param[in] polygon 非退化の三角形。
	/// @return 平面距離が半径以下で、射影が三角形内か、少なくとも1辺との距離が半径以下ならtrue。
	/// @details 接触点を出力する同名overloadへ委譲し、面・辺・頂点での等号接触を含む。
	bool CheckHit(const Sphere& sphere, const Polygon& polygon); //球体とポリゴン
	/// @brief 球と三角形の接触を調べ、面または最初に成立した辺の点を出力する。
	/// @param[in] sphere 半径0以上の球。
	/// @param[in] polygon 非退化の三角形。
	/// @param[out] contact 平面距離が半径より大きければ不変。それ以外は射影点、その後は調べた辺の最近点で順に更新し、false時にも変わり得る。
	/// @return 平面距離が半径以下で、射影が三角形内か、いずれかの辺との距離が半径以下ならtrue。
	/// @details 面の射影を先に調べ、外側ならp0-p1、p1-p2、p2-p0の順に辺を調べる。等号接触を含む。
	/// @note 辺では最初に成立した点を返し、すべての辺から最も近い接触点を選び直す処理ではない。
	bool CheckHit(const Sphere& sphere, const Polygon& polygon, DirectX::SimpleMath::Vector3& contact); //同上
	/// @brief 2球の内部が重なるかを調べる。
	/// @param[in] sphere1 第1球の値。半径は0以上。
	/// @param[in] sphere2 第2球の値。半径は0以上。
	/// @return 中心距離二乗が半径和の二乗より小さければtrue。
	/// @note 等号の接線接触は含まず、渡した球の位置や半径は変更しない。
	bool CheckHit(Sphere sphere1, Sphere sphere2); //球体と球体
	/// @brief 2球の内部の重なりを調べ、第2球面上の点を求める。
	/// @param[in] sphere1 第1球の値。半径は0以上。
	/// @param[in] sphere2 第2球の値。半径は0以上。
	/// @param[out] contact 重なった場合だけ、第2中心から第1中心への方向へ第2半径だけ離した点を代入する。falseなら不変。
	/// @return 中心距離二乗が半径和の二乗より小さければtrue。接線だけの接触はfalse。
	/// @pre 接触方向が必要な場合は、2球の中心が一致しないこと。
	/// @note 中心一致時の方向の代替処理はなく、球面上の接触点としての妥当性を保証しない。入力球は変更しない。
	bool CheckHit(Sphere sphere1, Sphere sphere2, DirectX::SimpleMath::Vector3& contact); //同上
	/// @brief 2つの軸平行ボックスの閉区間の重なりを調べる。
	/// @param[in] p1 各軸でmin <= maxを満たす第1ボックス。
	/// @param[in] p2 各軸でmin <= maxを満たす第2ボックス。
	/// @return X/Y/Zすべての閉区間が重なるか接していればtrue。
	/// @note 面・辺・頂点だけの接触や寸法0を含み、min/max順序は補正しない。
	bool CheckHit(AABB p1, AABB p2); // AABBとAABB

	//内積・外積
	/// @brief 3成分の内積を計算する。
	/// @param[in] v1 第1ベクトル。
	/// @param[in] v2 第2ベクトル。
	/// @return 対応成分の積の和。単位は両入力の単位の積。
	float Dot(const DirectX::SimpleMath::Vector3& v1, const DirectX::SimpleMath::Vector3& v2);
	/// @brief 頂点順や方向の計算に使う3次元外積を求める。
	/// @param[in] v1 第1ベクトル。
	/// @param[in] v2 第2ベクトル。
	/// @return v1とv2の外積。正規化はせず、単位は両入力の単位の積。
	DirectX::SimpleMath::Vector3 Cross(const DirectX::SimpleMath::Vector3& v1, const DirectX::SimpleMath::Vector3& v2);


	/// @brief 点に最も近い有限線分上の点を3次元で求める。
	/// @param[in] point 最近点を求める対象位置。
	/// @param[in] segment 対象の有限線分。
	/// @return 射影係数を0から1へ制限した最近点。ゼロ長線分なら始点。
	/// @note XYZすべてを使い、XZ専用のClosestXZとは座標成分と射影出力の契約が異なる。
	DirectX::SimpleMath::Vector3 ClosestPointOnSegment(const DirectX::SimpleMath::Vector3& point, const Segment& segment);
	/// @brief 点と有限線分の距離の二乗を求める。
	/// @param[in] point 対象位置。
	/// @param[in] segment 対象線分。
	/// @return 最近点までの3次元距離二乗（距離単位の二乗）。ゼロ長なら始点までの距離二乗。
	float DistanceSquaredPointToSegment(const DirectX::SimpleMath::Vector3& point, const Segment& segment);
	/// @brief 線分上の最近点と、そこまでの距離二乗を求める。
	/// @param[in] point 対象位置。
	/// @param[in] segment 対象線分。
	/// @param[out] contact ClosestPointOnSegment()で得た最近点を代入する。ゼロ長なら始点。
	/// @return pointとcontactの3次元距離二乗（距離単位の二乗）。
	float DistanceSquaredPointToSegment(const DirectX::SimpleMath::Vector3& point, const Segment& segment, DirectX::SimpleMath::Vector3& contact);
	/// @brief 点と有限線分の距離を求める。
	/// @param[in] point 対象位置。
	/// @param[in] segment 対象線分。
	/// @return 最近点までの3次元距離（入力と同じ距離単位）。ゼロ長なら始点までの距離。
	float DistancePointToSegment(const DirectX::SimpleMath::Vector3& point, const Segment& segment);
	/// @brief 線分上の最近点と、そこまでの距離を求める。
	/// @param[in] point 対象位置。
	/// @param[in] segment 対象線分。
	/// @param[out] contact ClosestPointOnSegment()で得た最近点を代入する。ゼロ長なら始点。
	/// @return pointとcontactの3次元距離（入力と同じ距離単位）。
	float DistancePointToSegment(const DirectX::SimpleMath::Vector3& point, const Segment& segment, DirectX::SimpleMath::Vector3& contact);
	/// @brief 点と平面から、法線二乗で割った距離計算値を求める。
	/// @param[in] point 対象位置。
	/// @param[in] plane 平面上の点と非零法線。通常の距離が必要なら法線を単位長にする。
	/// @return abs(dot(point-plane.point,n)/dot(n,n))の値。単位法線なら幾何学的距離（入力と同じ距離単位）。
	/// @note 非単位法線では通常の距離と一致せず、零法線の除算保護や正規化も行わない。
	float DistancePointToPlane(const DirectX::SimpleMath::Vector3& point, const Plane& plane);
	/// @brief 点を平面へ垂直射影する。
	/// @param[in] point 射影する位置。
	/// @param[in] plane 平面上の点と非零法線。単位長でなくてもよい。
	/// @return pointから法線方向成分を取り除いた位置（入力と同じ距離単位）。
	/// @note 法線二乗で除算し、零法線の代替処理や入力値の検証は行わない。
	DirectX::SimpleMath::Vector3 ProjectPointToPlane(const DirectX::SimpleMath::Vector3& point, const Plane& plane);
	/// @brief 三角形の各辺に対する内側の符号を調べる。
	/// @param[in] point 三角形と同じ平面上にある点。
	/// @param[in] polygon 非退化の三角形。
	/// @return 各辺との外積と三角形法線との内積がすべて0以上ならtrue。辺・頂点上も含む。
	/// @note 点が平面上かは検査しない。退化三角形の検査もなく、零法線では内部判定として使えない。
	bool PointInTriangle(const DirectX::SimpleMath::Vector3& point, const Polygon& polygon);
	/// @brief 平面への射影と3辺への距離から三角形上の最近点を求める。
	/// @param[in] point 対象位置。
	/// @param[in] polygon 非退化の三角形。
	/// @return 射影が三角形内なら射影点、外側なら3辺の最近点のうち距離二乗が最小の点。
	/// @note XYZすべてを使い、同距離の選択は比較分岐に従う。退化三角形への代替処理はない。
	DirectX::SimpleMath::Vector3 ClosestPointOnTriangle(const DirectX::SimpleMath::Vector3& point, const Polygon& polygon);
	/// @brief 三角形の頂点順に対応する正規化法線を求める。
	/// @param[in] polygon p1-p0とp2-p0が平行でない非退化三角形。
	/// @return (p1-p0)と(p2-p0)の外積を正規化した法線。
	/// @note 面積0の場合の代替方向は用意せず、有限性や単位長を保証する入力検査は行わない。
	DirectX::SimpleMath::Vector3 GetNormal(const Polygon& polygon);

	//球体を当たった後の地点に動かす
	/// @brief 移動直線と接触点を中心とする球面から、中心位置の候補を求める。
	/// @param[in] capsule 球中心の移動方向を始点と終点で表す線分。
	/// @param[in] radius 接触点から離す半径（0以上、距離単位）。
	/// @param[in] polygon 現行実装では参照しない。三角形との交差判定や位置制限には使わない。
	/// @param[in] contact 計算球面の中心として使う接触点。
	/// @param[out] distance 実根があれば小さい方の符号付き移動量（距離単位）を代入する。ゼロ長または実根なしでは不変。
	/// @return 実根があれば始点から正規化移動方向へdistanceだけ進めた候補位置。それ以外は始点。入力線分は変更しない。
	/// @pre 通常の方向計算には有限で非零の移動方向を渡し、演算が表現可能な範囲の値を使うこと。
	/// @note 根の符号や線分長で移動量を制限しないため、始点より後方や終点より先の候補も返す。実際の衝突成立を保証する関数ではない。
	/// ゼロ長では始点を返すが、方向の正規化はその長さ判定より前に実行する。
	DirectX::SimpleMath::Vector3 moveSphere(const Segment& capsule, const float& radius, const Polygon& polygon, const DirectX::SimpleMath::Vector3& contact, float& distance);
	/// @brief 接触点から球中心への方向に、半径だけ離した位置候補を返す。
	/// @param[in] sphere 中心方向と半径（0以上）を参照する球。
	/// @param[in] polygon 現行実装では参照しない三角形。
	/// @param[in] contact 候補位置の基準とする接触点。
	/// @return contactからsphere.center方向へ半径だけ離した位置の値。入力球自体は移動しない。
	/// @pre 球中心と接触点が一致せず、入力値と計算結果が有限な範囲であること。
	/// @note 方向を正規化するだけで、三角形との判定やゼロ方向の代替処理は行わない。
	DirectX::SimpleMath::Vector3 moveSphere(const Sphere& sphere, const Polygon& polygon, const DirectX::SimpleMath::Vector3& contact);

	/// @brief 中心と3軸の全幅から軸平行ボックスを作る。
	/// @param[in] centerposition ボックスの中心位置。
	/// @param[in] width X方向の全幅（距離単位）。負値は絶対値を使う。
	/// @param[in] height Y方向の全高（距離単位）。負値は絶対値を使う。
	/// @param[in] depth Z方向の全奥行き（距離単位）。負値は絶対値を使う。
	/// @return 中心から各寸法の絶対値の半分を加減したmin/maxを持つボックス。寸法0も許す。
	/// @note 有限性や演算のオーバーフローは検証しない。
	AABB SetAABB(DirectX::SimpleMath::Vector3 centerposition, float width, float height, float depth);
}