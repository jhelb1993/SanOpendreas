#pragma once
#include <math.h>
#include <stdint.h>

namespace contacts {

struct Vec {
    float x,y,z;
    Vec operator+(Vec v) const { return {x+v.x,y+v.y,z+v.z}; }
    Vec operator-(Vec v) const { return {x-v.x,y-v.y,z-v.z}; }
    Vec operator*(float k) const { return {x*k,y*k,z*k}; }
    float dot(Vec v) const { return x*v.x+y*v.y+z*v.z; }
    Vec cross(Vec v) const { return {y*v.z-z*v.y,z*v.x-x*v.z,x*v.y-y*v.x}; }
    float length() const { return sqrtf(dot(*this)); }
};

// Closest squared distance between a vertical body capsule's centre line
// and a box, in box coordinates. Split at face crossings: each interval
// has a quadratic distance with at most one interior minimum.
inline bool capsuleBox(const float* foot, bool down, const float* origin,
                       const float axes[3][3], const float* box, float radius) {
	float a[3], v[3], cuts[8] = {0,1};
	int n = 2;
	for (int i=0; i<3; ++i) {
		const auto& u = axes[i];
		a[i] = (foot[0]-origin[0])*u[0] + (foot[1]-origin[1])*u[1] +
		       (foot[2]-origin[2]+.35f)*u[2];
		v[i] = (down ? .10f : 1.20f)*u[2];
		if (fmaxf(a[i],a[i]+v[i]) < box[i]-radius ||
		    fminf(a[i],a[i]+v[i]) > box[i+3]+radius) return false;
		if (fabsf(v[i]) < .00001f) continue;
		for (int j=i; j<=i+3; j+=3) {
			const float t = (box[j]-a[i])/v[i];
			if (!(t>0 && t<1)) continue;
			int k=n++;
			while (cuts[k-1]>t) { cuts[k]=cuts[k-1]; --k; }
			cuts[k]=t;
		}
	}
	for (int k=1; k<n; ++k) {
		const float mid=(cuts[k-1]+cuts[k])*.5f;
		float slope=0, curvature=0;
		for (int i=0; i<3; ++i) {
			const float p=a[i]+mid*v[i];
			if (p>=box[i] && p<=box[i+3]) continue;
			slope+=(a[i]-(p<box[i] ? box[i] : box[i+3]))*v[i];
			curvature+=v[i]*v[i];
		}
		const float t=curvature>0 ? fminf(cuts[k],fmaxf(cuts[k-1],-slope/curvature)) : mid;
		float sum=0;
		for (int i=0; i<3; ++i) {
			const float p=a[i]+t*v[i];
			const float d=p-fminf(box[i+3],fmaxf(box[i],p));
			sum+=d*d;
		}
		if (sum<=radius*radius) return true;
	}
	return false;
}

// Separating axis theorem for two oriented boxes. Q12 rotation, Q8 metres.
// The cheap face tests reject distant pairs before the nine edge axes.
inline bool boxes(const float* center, const float basis[3][3], const float* half,
                  const float* origin, const float axes[3][3], const float* box) {
	constexpr int one=4096;
	// Quantize in world space once so exchanging the boxes only reverses
	// the sign of the displacement and the edge cross products.
	int u[3][3], v[3][3], ar[3][3], delta[3], a[3], b[3];
	auto mag=[](int x) { return x<0 ? -x : x; };
	for (int i=0; i<3; ++i) {
		const float extent=(box[i+3]-box[i])*.5f;
		if (!(half[i]>=0 && half[i]<8192 && extent>=0 && extent<8192)) return false;
		a[i]=int(half[i]*256+.5f);
		b[i]=int(extent*256+.5f);
		float d=center[i]-origin[i];
		for (int j=0; j<3; ++j) {
			if (!(fabsf(axes[i][j])<2 && fabsf(basis[i][j])<2)) return false;
			u[i][j]=int(axes[i][j]*one);
			v[i][j]=int(basis[i][j]*one);
			d-=(box[j]+box[j+3])*.5f*axes[j][i];
		}
		if (!(fabsf(d)<32768)) return false;
		delta[i]=int(d*256);
	}
	auto separates=[&](const int* axis, int64_t reach) {
		int64_t d=0;
		for (int i=0; i<3; ++i) d+=int64_t(delta[i])*axis[i];
		return d>reach || d< -reach;
	};
	for (int i=0; i<3; ++i) {
		int64_t reach=int64_t(b[i]+1)*one;
		for (int j=0; j<3; ++j) {
			int dot=0;
			for (int k=0; k<3; ++k) dot+=u[i][k]*v[j][k];
			ar[i][j]=(mag(dot)>>12)+1;
			reach+=int64_t(a[j])*ar[i][j];
		}
		if (separates(u[i],reach)) return false;
	}
	for (int j=0; j<3; ++j) {
		int64_t reach=int64_t(a[j]+1)*one;
		for (int i=0; i<3; ++i) reach+=int64_t(b[i])*ar[i][j];
		if (separates(v[j],reach)) return false;
	}
	for (int i=0; i<3; ++i) for (int j=0; j<3; ++j) {
		const int k=(i+1)%3, l=(i+2)%3, m=(j+1)%3, n=(j+2)%3;
		const int64_t reach=int64_t(b[k])*ar[l][j]+int64_t(b[l])*ar[k][j]+
		                    int64_t(a[m])*ar[i][n]+int64_t(a[n])*ar[i][m]+one;
		int cross[3];
		for (int q=0; q<3; ++q) {
			const int x=(q+1)%3, y=(q+2)%3;
			cross[q]=(u[i][x]*v[j][y]-u[i][y]*v[j][x])/one;
		}
		if (separates(cross,reach)) return false;
	}
	return true;
}
// Check the space occupied by a fallen body, allowing for a tilted car.
// Reject side contacts, a roof below the feet and a clear gap overhead.
inline bool trapped(const float* foot, const float* up, const float* lo, const float* hi) {
	float enter=.15f, leave=.65f;
	for (int i=0;i<3;++i) {
		if (fabsf(up[i])<.0001f) {
			if (foot[i]<=lo[i] || foot[i]>=hi[i]) return false;
			continue;
		}
		const float a=(lo[i]-foot[i])/up[i], b=(hi[i]-foot[i])/up[i];
		enter=fmaxf(enter,fminf(a,b));
		leave=fminf(leave,fmaxf(a,b));
		if (leave<=enter) return false;
	}
	return true;
}
} // namespace contacts
