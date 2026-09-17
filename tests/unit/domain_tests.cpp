#include <QtTest>
#include "domain/calculator.h"
using namespace pbt::domain;
class DomainTests : public QObject {
    Q_OBJECT
private slots:
    void directLoad();
    void linearPositive();
    void linearNegative();
    void linearRejectsPolarity();
    void parallelLoads();
    void scenarioEnergy();
    void profileWarning();
    void containerAggregates();
    void connectionDirectionComesFromPorts();
    void rejectsInvalidScenario();
    void rejectsInvalidProfile();
    void rejectsContainerCycle();
    void removesComponentConnectionsAndEmptyRails();
};
static void join(Project& p,const NetId& rail,const PortId& a,const PortId& b){QVERIFY(p.schematic.addConnection(rail,{newId<ConnectionTag>(),a,b}).accepted);}
static Project chain(Component converter,VoltageV sourceVoltage,PowerW loadPower){Project p;p.name="test";auto source=makeSource("source",sourceVoltage);auto load=makeLoad("load",loadPower);auto n1=makeNet("input"),n2=makeNet("output");auto so=*source.output,ci=*converter.input,co=*converter.output,li=*load.input;p.schematic.addComponent(source);p.schematic.addComponent(converter);p.schematic.addComponent(load);p.schematic.addNet(n1);p.schematic.addNet(n2);join(p,n1.id,so,ci);join(p,n2.id,li,co);return p;}
void DomainTests::directLoad(){Project p;auto s=makeSource("S",{28}),l=makeLoad("L",{10});auto n=makeNet("28V");auto sid=s.id;auto lid=l.id;auto so=*s.output;auto li=*l.input;p.schematic.addComponent(s);p.schematic.addComponent(l);p.schematic.addNet(n);join(p,n.id,li,so);auto r=Calculator{}.calculate(p);QCOMPARE(r.status,AnalysisStatus::Valid);QCOMPARE(r.totalSourcePower.value,10.0);QCOMPARE(r.components[lid].input.value,10.0);QCOMPARE(r.components[sid].current.value,10.0/28.0);}
void DomainTests::linearPositive(){auto c=makeLinearConverter("LDO",{5});auto id=c.id;auto p=chain(c,{12},{10});auto r=Calculator{}.calculate(p);QCOMPARE(r.components[id].input.value,24.0);QCOMPARE(r.components[id].loss.value,14.0);}
void DomainTests::linearNegative(){auto c=makeLinearConverter("LDO-",{-5});auto id=c.id;auto p=chain(c,{-12},{10});auto r=Calculator{}.calculate(p);QCOMPARE(r.components[id].input.value,24.0);QCOMPARE(r.components[id].loss.value,14.0);}
void DomainTests::linearRejectsPolarity(){auto c=makeLinearConverter("bad",{-5});auto p=chain(c,{12},{10});auto r=Calculator{}.calculate(p);QCOMPARE(r.status,AnalysisStatus::Incomplete);}
void DomainTests::parallelLoads(){Project p;auto s=makeSource("S",{10}),a=makeLoad("A",{3}),b=makeLoad("B",{7});auto n=makeNet("rail");auto so=*s.output,ai=*a.input,bi=*b.input;p.schematic.addComponent(s);p.schematic.addComponent(a);p.schematic.addComponent(b);p.schematic.addNet(n);join(p,n.id,so,ai);join(p,n.id,bi,so);QCOMPARE(Calculator{}.calculate(p).totalSourcePower.value,10.0);}
void DomainTests::scenarioEnergy(){Project p;auto s=makeSource("S",{5}),l=makeLoad("L",{2});auto n=makeNet("r");auto so=*s.output,li=*l.input;p.schematic.addComponent(s);p.schematic.addComponent(l);p.schematic.addNet(n);join(p,n.id,so,li);OperatingMode m{newId<ModeTag>(),"veille",{{s.id,true},{l.id,true}}};p.modes[m.id]=m;OperationalScenario sc{newId<ScenarioTag>(),"mission",1.2,{{m.id,{30}}}};p.scenarios[sc.id]=sc;auto r=Calculator{}.calculateScenarios(p);QCOMPARE(r[0].nominalEnergyJ,60.0);QCOMPARE(r[0].marginEnergyJ,72.0);}
void DomainTests::profileWarning(){Project p;auto s=makeSource("S",{5}),l=makeLoad("L",{10});auto n=makeNet("r");auto so=*s.output,li=*l.input;p.schematic.addComponent(s);p.schematic.addComponent(l);p.schematic.addNet(n);join(p,n.id,li,so);AnalysisProfile f;f.id=newId<ProfileTag>();f.sourcePowerMax[s.id]={5};p.profiles[f.id]=f;QCOMPARE(Calculator{}.calculate(p,{},f.id).status,AnalysisStatus::Warning);}
void DomainTests::containerAggregates(){auto cv=makeLinearConverter("LDO",{5});auto cvId=cv.id;auto p=chain(cv,{12},{10});ComponentId loadId;for(auto&[id,c]:p.schematic.components())if(std::holds_alternative<ConstantPowerLoadSpec>(c.spec))loadId=id;Container box{newId<ContainerTag>(),"Payload",{}, {cvId,loadId}};auto boxId=box.id;QVERIFY(p.schematic.addContainer(box).accepted);auto r=Calculator{}.calculate(p);QCOMPARE(r.containers[boxId].input.value,24.0);QCOMPARE(r.containers[boxId].output.value,0.0);QCOMPARE(r.containers[boxId].loss.value,24.0);}
void DomainTests::connectionDirectionComesFromPorts(){Project p;auto source=makeSource("S",{12}),first=makeLoad("A",{2}),second=makeLoad("B",{3});auto rail=makeNet("12 V");p.schematic.addComponent(source);p.schematic.addComponent(first);p.schematic.addComponent(second);p.schematic.addNet(rail);QVERIFY(p.schematic.addConnection(rail.id,{newId<ConnectionTag>(),first.input,source.output}).accepted);QVERIFY(p.schematic.addConnection(rail.id,{newId<ConnectionTag>(),source.output,second.input}).accepted);QCOMPARE(Calculator{}.calculate(p).totalSourcePower.value,5.0);auto otherRail=makeNet("other");p.schematic.addNet(otherRail);QVERIFY(!p.schematic.addConnection(otherRail.id,{newId<ConnectionTag>(),source.output,first.input}).accepted);}
void DomainTests::rejectsInvalidScenario(){Project p;auto scenarioId=newId<ScenarioTag>();p.scenarios[scenarioId]={scenarioId,"Invalid",0.5,{{newId<ModeTag>(),{0}}}};QVERIFY(!validateScenarios(p).accepted);auto results=Calculator{}.calculateScenarios(p);QCOMPARE(results.size(),size_t(1));QCOMPARE(results.front().status,AnalysisStatus::Incomplete);QCOMPARE(results.front().nominalEnergyJ,0.0);}
void DomainTests::rejectsInvalidProfile(){Project p;auto profileId=newId<ProfileTag>();AnalysisProfile profile{profileId,"Invalid"};profile.globalLossMax=PowerW{-1};p.profiles[profileId]=profile;QVERIFY(!validateProfiles(p).accepted);QCOMPARE(Calculator{}.calculate(p,std::nullopt,profileId).status,AnalysisStatus::Incomplete);}
void DomainTests::rejectsContainerCycle(){Project p;auto first=Container{newId<ContainerTag>(),"First"},second=Container{newId<ContainerTag>(),"Second"};auto firstId=first.id,secondId=second.id;QVERIFY(p.schematic.addContainer(first).accepted);second.parent=firstId;QVERIFY(p.schematic.addContainer(second).accepted);first.parent=secondId;QVERIFY(!p.schematic.updateContainer(first).accepted);}
void DomainTests::removesComponentConnectionsAndEmptyRails(){Project p;auto source=makeSource("S",{12}),load=makeLoad("L",{2});auto sourceId=source.id,loadId=load.id;auto rail=makeNet("rail");p.schematic.addComponent(source);p.schematic.addComponent(load);p.schematic.addNet(rail);join(p,rail.id,*source.output,*load.input);Container container{newId<ContainerTag>(),"Box",{}, {loadId}};auto containerId=container.id;p.schematic.addContainer(container);QVERIFY(p.schematic.removeComponent(loadId).accepted);QVERIFY(!p.schematic.components().contains(loadId));QVERIFY(p.schematic.nets().empty());QVERIFY(p.schematic.containers().at(containerId).components.empty());QVERIFY(!p.schematic.removeComponent(loadId).accepted);QVERIFY(p.schematic.components().contains(sourceId));}
QTEST_APPLESS_MAIN(DomainTests)
#include "domain_tests.moc"
