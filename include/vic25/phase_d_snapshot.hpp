#pragma once
// Phase D snapshot codec for the bounded Phase C-backed vertical slice.
// Format is version-locked and validates *both* the Phase C ledger and
// construction/industry/research/knowledge sidecar; not a generic migration.
#include "vic25/phase_d.hpp"
#include "vic25/phase_c_snapshot.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

namespace vic25::phased {
namespace detail {
template<class A,class X> void input(A& a,X& x) {a(x.good);a(x.per_unit);}
template<class A,class X> void construction(A& a,X& p) {
#define F(v) a(p.v)
    F(id);F(client);F(contractor);F(region);F(material_good);F(target_site);
    F(work_required);F(material_per_work);F(target_capacity);
    F(workers_per_work);F(cash_price_per_work);F(accepted_work);F(paid_work);
    F(capitalized_work);F(planned_work);F(capitalized_value);
    F(ready);F(commissioned);F(ready_month);
    F(permit_required);F(permit_valid);F(inspection_required);F(inspected);
    F(allow_accrued_invoice_commission);
#undef F
}
template<class A,class X>void work_package(A& a,X& p){
#define F(v) a(p.v)
    F(id);F(project);F(material_good);F(required_work);F(accepted_work);
    F(rejected_work);F(planned_work);F(material_per_work);F(workers_per_work);
    F(earliest_month);F(curing_months);F(finished_month);F(predecessors);
#undef F
}
template<class A,class X,class Fn> void vec(A& a,X& container,Fn each) {
    if constexpr(std::is_const_v<std::remove_reference_t<X>>) {
        a(static_cast<std::uint64_t>(container.size()));
        for(const auto& x:container) each(a,x);
    } else {
        std::uint64_t n{};a(n);
        if(n>2'000'000)throw std::runtime_error("Phase D oversized vector");
        container.clear();
        for(std::uint64_t i=0;i<n;++i) {
            typename X::value_type value{};
            each(a,value);
            container.push_back(std::move(value));
        }
    }
}
template<class A,class X,class Fn> void map(A& a,X& container,Fn each) {
    if constexpr(std::is_const_v<std::remove_reference_t<X>>) {
        a(static_cast<std::uint64_t>(container.size()));
        for(const auto& [key,value]:container) {a(key);each(a,value);}
    } else {
        std::uint64_t n{};a(n);
        if(n>2'000'000)throw std::runtime_error("Phase D oversized map");
        container.clear();
        for(std::uint64_t i=0;i<n;++i) {
            typename X::key_type key{};
            typename X::mapped_type value{};
            a(key);
            each(a,value);
            if(!container.emplace(std::move(key),std::move(value)).second)
                throw std::runtime_error("Phase D duplicate serialized key");
        }
    }
}
template<class A,class X>void industry_class(A& a,X& x){
    a(x.id);a(x.parent);a(x.description);
}
template<class A,class X>void resource_site(A& a,X& x){
#define F(v) a(x.v)
    F(id);F(site);F(owner);F(region);F(good);
    F(monthly_capacity);F(produced_this_month);F(cumulative_output);
    F(standing_biomass);F(renewal_per_month);F(carrying_capacity);
    F(workers_per_unit);F(site_service_per_unit);
    F(decline_ppm_active_month);F(decline_remainder);F(renewable);
    vec(a,x.operational_inputs_per_unit,[](auto& ar,auto& value){input(ar,value);});
#undef F
}
template<class A,class X>void production_run(A& a,X& x){
    a(x.recipe);a(x.month);a(x.batches);
}
template<class A,class X> void industry(A& a,X& x) {
    a(x.id);a(x.site);a(x.tech_id);a(x.industry_class);
    vec(a,x.inputs,[](auto& ar,auto& v){input(ar,v);});
    vec(a,x.outputs,[](auto& ar,auto& v){input(ar,v);});
    vec(a,x.byproducts,[](auto& ar,auto& v){input(ar,v);});
    a(x.nonmarket_waste_per_batch);
    a(x.workers_per_batch);a(x.capacity_per_batch);a(x.needs_retrofit);
    a(x.requires_same_stage_nonstorable_energy);
}
template<class A,class X> void research(A& a,X& x) {
#define F(v) a(x.v)
    F(id);F(holder);F(sponsor);F(lab_site);F(region);F(material_good);F(tech_id);
    F(material_per_work);F(required_evidence);F(verified_work);F(planned_work);
    F(workers_per_work);F(cash_cost_per_work);F(paid_work);F(reviewed);
#undef F
}
template<class A,class X>void technology(A& a,X& x){
    a(x.id);a(x.prerequisites);a(x.licensed_for_commercial_use);
}
template<class A,class X>void license(A& a,X& x){
    a(x.id);a(x.tech);a(x.grantor);a(x.grantee);
    a(x.actual_fee);a(x.valid_from);a(x.valid_until);a(x.paid);
}
template<class A,class X>void contact(A& a,X& x){
#define F(v) a(x.v)
    F(id);F(source);F(target);F(tech);F(required_instruction);
    F(verified_instruction);F(paid_instruction);
    F(teachers_per_work);F(tuition_per_work);F(planned_instruction);F(reviewed);
#undef F
}
// The v8 format is positional. Read and discard removed paid-course rows;
// already-settled cash and earned POP education belong to the Phase C payload.
inline void retired_courses(phasec::persistence_detail::BinaryWriter& a){
    a(std::uint64_t{0});
}
inline void retired_courses(phasec::persistence_detail::BinaryReader& a){
    std::uint64_t count{};a(count);
    if(count>2'000'000)throw std::runtime_error("Phase D oversized map");
    std::set<std::string> keys;
    for(std::uint64_t i=0;i<count;++i){
        std::string key,id,trainer,sponsor;
        Id trainee_slice{},resulting_slice{};
        People trainee_count{};
        std::uint8_t target_skill{};
        Quantity required{},verified{},paid{},planned{};
        Money fee{};
        bool certified{};
        a(key);a(id);a(trainer);a(sponsor);a(trainee_slice);a(trainee_count);
        a(target_skill);a(required);a(verified);a(paid);a(planned);a(fee);
        a(certified);a(resulting_slice);
        if(id!=key||required<=0||verified<0||paid>verified)
            throw std::runtime_error("invalid retired Phase D course row");
        if(!keys.emplace(std::move(key)).second)
            throw std::runtime_error("Phase D duplicate serialized key");
    }
}
template<class A,class X> void promotion(A& a,X& x) {
    a(x.holder);a(x.tech);a(x.next);
}
template<class A,class X> void adoption(A& a,X& x) {
    a(x.site);a(x.owner);a(x.tech);
}
template<class A,class X> void evidence(A& a,X& x) {
    a(x.project);a(x.month);a(x.units);
}
template<class A,class X> void state(A& a,X& d) {
    map(a,d.constructions,[](auto& ar,auto& v){construction(ar,v);});
    map(a,d.work_packages,[](auto& ar,auto& v){work_package(ar,v);});
    map(a,d.industry_classes,[](auto& ar,auto& v){industry_class(ar,v);});
    a(d.site_archetypes);
    map(a,d.resource_sites,[](auto& ar,auto& v){resource_site(ar,v);});
    a(d.cumulative_nonmarket_waste);
    map(a,d.recipes,[](auto& ar,auto& v){industry(ar,v);});
    vec(a,d.actual_production_runs,[](auto& ar,auto& v){production_run(ar,v);});
    map(a,d.researches,[](auto& ar,auto& v){research(ar,v);});
    map(a,d.technologies,[](auto& ar,auto& v){technology(ar,v);});
    map(a,d.licenses,[](auto& ar,auto& v){license(ar,v);});
    map(a,d.contacts,[](auto& ar,auto& v){contact(ar,v);});
    retired_courses(a);
    a(d.knowledge);a(d.active_site_tech);
    map(a,d.promotions,[](auto& ar,auto& vec_value) {
        vec(ar,vec_value,[](auto& a1,auto& e){promotion(a1,e);});
    });
    map(a,d.pending_adoptions,[](auto& ar,auto& vec_value) {
        vec(ar,vec_value,[](auto& a1,auto& e){adoption(a1,e);});
    });
    vec(a,d.research_evidence,[](auto& ar,auto& e){evidence(ar,e);});
    a(d.journal);a(d.event_sequence);a(d.opening_month);
}
template<class A,class X> void power(A& a,X& d) {
    map(a,d.grids,[](auto& ar,auto& v){
        ar(v.site);ar(v.technique);ar(v.transfer_limit);ar(v.loss_per_run);ar(v.rate);
    });
    vec(a,d.deliveries,[](auto& ar,auto& v){
        ar(v.region);ar(v.month);ar(v.day);ar(v.runs);ar(v.generated);ar(v.loss);
        ar(v.curtailed);ar(v.requested);ar(v.delivered);ar(v.paid);
        vec(ar,v.draws,[](auto& stream,auto& row){
            stream(row.recipe);stream(row.requested);stream(row.batches);
        });
    });
}
} // namespace detail

struct SnapshotCodec {
    static constexpr const char* magic="VIC25_PHASED_SNAPSHOT_8";
    static constexpr const char* contract_version="phase-d-cpp/0.8";
    static constexpr const char* grid_magic="VIC25_PHASED_SNAPSHOT_9";
    static constexpr const char* grid_version="phase-d-cpp/0.9";
    static constexpr const char* grid_contract="phase-c-grid/1.0";
    static std::string encode(const World& w) {
        w.validate();
        const auto core_payload=phasec::SnapshotCodec::encode(w.core_);
        std::ostringstream payload(std::ios::binary|std::ios::out);
        phasec::persistence_detail::BinaryWriter ar{payload};
        const bool grid=!w.domain_.grids.empty();
        ar(std::string(grid?grid_magic:magic));
        ar(std::string(grid?grid_version:contract_version));
        ar(std::string("phase-d-common/1.0"));
        ar(std::string("phase-j-resource-flow/1.0"));
        ar(std::string("checked-int64/1"));
        ar(core_payload);
        detail::state(ar,w.domain_);
        if(grid) {
            ar(std::string(grid_contract));
            detail::power(ar,w.domain_);
        }
        const std::string bytes=payload.str();
        std::ostringstream trailer(std::ios::binary|std::ios::out);
        phasec::persistence_detail::BinaryWriter check{trailer};
        check(phasec::persistence_detail::checksum(bytes));
        return bytes+trailer.str();
    }
    static World decode(const std::string& bytes) {
        if(bytes.size()<48||bytes.size()>512'000'000)
            throw std::runtime_error("Phase D unsupported snapshot length");
        std::istringstream stream(bytes,std::ios::binary|std::ios::in);
        phasec::persistence_detail::BinaryReader rd{stream};
        std::string file_magic,ver,design_ver,resource_ver,numeric_ver,core_payload;
        rd(file_magic);rd(ver);rd(design_ver);rd(resource_ver);rd(numeric_ver);
        const bool grid=file_magic==grid_magic&&ver==grid_version;
        if((!grid&&(file_magic!=magic || ver!=contract_version)) ||
           design_ver!="phase-d-common/1.0" ||
           resource_ver!="phase-j-resource-flow/1.0" ||
           numeric_ver!="checked-int64/1")
            throw std::runtime_error("Phase D snapshot schema or contract mismatch");
        rd(core_payload);
        World candidate;
        candidate.core_=phasec::SnapshotCodec::decode(core_payload);
        detail::state(rd,candidate.domain_);
        if(grid) {
            std::string contract;
            rd(contract);
            if(contract!=grid_contract)throw std::runtime_error("unknown grid contract");
            detail::power(rd,candidate.domain_);
            if(candidate.domain_.grids.empty())throw std::runtime_error("empty grid extension");
        }
        std::uint64_t expected{};
        rd(expected);
        if(stream.peek()!=std::char_traits<char>::eof() ||
           expected!=phasec::persistence_detail::checksum(
                bytes.substr(0,bytes.size()-sizeof(std::uint64_t))))
            throw std::runtime_error("Phase D snapshot checksum mismatch");
        candidate.domain_.project_administration(candidate.core_);
        candidate.validate();
        return candidate;
    }
    static void save(const World& w,const std::filesystem::path& target) {
        if(std::filesystem::exists(target))
            throw std::runtime_error("refusing to overwrite Phase D checkpoint");
        const auto bytes=encode(w);
        const auto tmp=target.string()+".uncommitted";
        {
            std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
            if(!out)throw std::runtime_error("Phase D checkpoint temp open failed");
            out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
            out.flush();
            if(!out)throw std::runtime_error("Phase D checkpoint write failed");
        }
        std::filesystem::rename(tmp,target);
    }
    static World load(const std::filesystem::path& target) {
        std::ifstream in(target,std::ios::binary);
        if(!in)throw std::runtime_error("Phase D checkpoint missing");
        const std::string bytes{std::istreambuf_iterator<char>{in},
                                std::istreambuf_iterator<char>{}};
        return decode(bytes);
    }
};
} // namespace vic25::phased
